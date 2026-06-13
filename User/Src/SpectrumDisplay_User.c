#include "SpectrumDisplay_User.h"

#include <stdio.h>
#include "BoardComm_User.h"
#include "lcd.h"
#include "led.h"

static SpectrumDisplayState display_state;
static uint16_t display_points_mv[SPECTRUM_DISPLAY_POINT_COUNT];
static uint32_t display_last_rx_count = 0;
static uint32_t display_last_refresh_tick = 0;

static uint16_t Spectrum_ReadU16(const uint8_t *buf, uint8_t *pos)
{
  uint16_t value = (uint16_t)buf[*pos];
  value |= (uint16_t)buf[(uint8_t)(*pos + 1U)] << 8;
  *pos = (uint8_t)(*pos + 2U);
  return value;
}

static uint32_t Spectrum_ReadU32(const uint8_t *buf, uint8_t *pos)
{
  uint32_t value = (uint32_t)buf[*pos];
  value |= (uint32_t)buf[(uint8_t)(*pos + 1U)] << 8;
  value |= (uint32_t)buf[(uint8_t)(*pos + 2U)] << 16;
  value |= (uint32_t)buf[(uint8_t)(*pos + 3U)] << 24;
  *pos = (uint8_t)(*pos + 4U);
  return value;
}

static const char *Spectrum_ModeText(uint8_t mode)
{
  return (mode == 0U) ? "LO" : "SWEEP";
}

static const char *Spectrum_StateText(uint8_t state)
{
  switch (state)
  {
    case 0U: return "IDLE";
    case 1U: return "RUN";
    case 2U: return "DONE";
    default: return "UNK";
  }
}

static void Spectrum_ParseStatus(const uint8_t *data, uint8_t len)
{
  uint8_t pos = 0;

  if ((data == 0) || (len < 20U))
  {
    return;
  }

  display_state.mode = data[pos++];
  display_state.state = data[pos++];
  display_state.rf_khz = Spectrum_ReadU32(data, &pos);
  display_state.lo_khz = Spectrum_ReadU32(data, &pos);
  display_state.point_index = Spectrum_ReadU16(data, &pos);
  display_state.amplitude_mv = Spectrum_ReadU16(data, &pos);
  display_state.peak_index = Spectrum_ReadU16(data, &pos);
  display_state.peak_amplitude_mv = Spectrum_ReadU16(data, &pos);
  display_state.spur_count = data[pos++];
  display_state.pll_locked = data[pos++];
}

static void Spectrum_ParsePoint(const uint8_t *data, uint8_t len)
{
  uint8_t pos = 0;
  uint16_t index;

  if ((data == 0) || (len < 9U))
  {
    return;
  }

  index = Spectrum_ReadU16(data, &pos);
  display_state.rf_khz = Spectrum_ReadU32(data, &pos);
  display_state.amplitude_mv = Spectrum_ReadU16(data, &pos);
  display_state.pll_locked = data[pos++];
  display_state.point_index = index;
  display_state.state = 1U;

  if (index < SPECTRUM_DISPLAY_POINT_COUNT)
  {
    display_points_mv[index] = display_state.amplitude_mv;
    if (display_state.amplitude_mv > display_state.peak_amplitude_mv)
    {
      display_state.peak_amplitude_mv = display_state.amplitude_mv;
      display_state.peak_index = index;
    }
  }
}

static void Spectrum_ParseResult(const uint8_t *data, uint8_t len)
{
  uint8_t pos = 0;

  if ((data == 0) || (len < 5U))
  {
    return;
  }

  display_state.peak_index = Spectrum_ReadU16(data, &pos);
  display_state.peak_amplitude_mv = Spectrum_ReadU16(data, &pos);
  display_state.spur_count = data[pos++];
  display_state.state = 2U;
}

static uint32_t Spectrum_IndexToRfKHz(uint16_t index)
{
  return SPECTRUM_DISPLAY_RF_START_KHZ + ((uint32_t)index * SPECTRUM_DISPLAY_STEP_KHZ);
}

static void Spectrum_DrawBars(void)
{
  uint16_t graph_x = 10;
  uint16_t graph_y = 180;
  uint16_t graph_w = 300;
  uint16_t graph_h = 90;
  uint16_t max_mv = display_state.peak_amplitude_mv;

  if (max_mv == 0U)
  {
    max_mv = 1U;
  }

  lcd_draw_rectangle(graph_x, graph_y, graph_x + graph_w, graph_y + graph_h, BLUE);

  for (uint16_t x = 0; x < graph_w; x++)
  {
    uint16_t index = (uint16_t)((uint32_t)x * SPECTRUM_DISPLAY_POINT_COUNT / graph_w);
    uint16_t value = display_points_mv[index];
    uint16_t bar_h = (uint16_t)((uint32_t)value * graph_h / max_mv);

    if (bar_h > graph_h)
    {
      bar_h = graph_h;
    }

    lcd_draw_line((uint16_t)(graph_x + x), (uint16_t)(graph_y + graph_h),
                  (uint16_t)(graph_x + x), (uint16_t)(graph_y + graph_h - bar_h), GREEN);
  }
}

static void Spectrum_RefreshLcd(void)
{
  char line[40];
  uint32_t peak_rf_khz = Spectrum_IndexToRfKHz(display_state.peak_index);

  lcd_fill(0, 0, 319, 279, WHITE);
  lcd_show_string(10, 10, 300, 24, 24, "80-100MHz SA", RED);

  sprintf(line, "MODE:%s STATE:%s", Spectrum_ModeText(display_state.mode), Spectrum_StateText(display_state.state));
  lcd_show_string(10, 45, 300, 16, 16, line, BLACK);

  sprintf(line, "RF:%lu.%03luMHz", display_state.rf_khz / 1000UL, display_state.rf_khz % 1000UL);
  lcd_show_string(10, 65, 300, 16, 16, line, BLACK);

  sprintf(line, "LO:%lu.%03luMHz LOCK:%u", display_state.lo_khz / 1000UL, display_state.lo_khz % 1000UL, display_state.pll_locked);
  lcd_show_string(10, 85, 300, 16, 16, line, BLACK);

  sprintf(line, "POINT:%u/%u AMP:%umV", display_state.point_index + 1U, SPECTRUM_DISPLAY_POINT_COUNT, display_state.amplitude_mv);
  lcd_show_string(10, 105, 300, 16, 16, line, BLACK);

  sprintf(line, "PEAK:%lu.%03luMHz %umV", peak_rf_khz / 1000UL, peak_rf_khz % 1000UL, display_state.peak_amplitude_mv);
  lcd_show_string(10, 125, 300, 16, 16, line, BLACK);

  sprintf(line, "SPUR:%u RX:%u ERR:%u", display_state.spur_count,
          (unsigned int)display_state.rx_count, (unsigned int)display_state.error_count);
  lcd_show_string(10, 145, 300, 16, 16, line, BLACK);

  Spectrum_DrawBars();
}

void SpectrumDisplay_Init(void)
{
  for (uint16_t i = 0; i < SPECTRUM_DISPLAY_POINT_COUNT; i++)
  {
    display_points_mv[i] = 0;
  }

  display_state.mode = 1U;
  display_state.state = 0U;
  display_state.rf_khz = SPECTRUM_DISPLAY_RF_START_KHZ;
  display_state.lo_khz = SPECTRUM_DISPLAY_RF_START_KHZ + 10000UL;
  display_state.point_index = 0;
  display_state.amplitude_mv = 0;
  display_state.peak_index = 0;
  display_state.peak_amplitude_mv = 0;
  display_state.spur_count = 0;
  display_state.pll_locked = 0;
  display_state.rx_count = 0;
  display_state.error_count = 0;

  lcd_clear(WHITE);
  Spectrum_RefreshLcd();
}

void SpectrumDisplay_Task(void)
{
  BoardComm_State comm_state = BoardComm_GetState();
  uint32_t now = HAL_GetTick();

  display_state.rx_count = comm_state.rx_count;
  display_state.error_count = comm_state.error_count;

  if (comm_state.rx_count != display_last_rx_count)
  {
    display_last_rx_count = comm_state.rx_count;

    if ((comm_state.last_status == BOARD_COMM_OK) && (comm_state.last_cmd == BOARD_COMM_CMD_SYS_STATUS))
    {
      Spectrum_ParseStatus(comm_state.last_data, comm_state.last_len);
    }
    else if ((comm_state.last_status == BOARD_COMM_OK) && (comm_state.last_cmd == BOARD_COMM_CMD_SWEEP_POINT))
    {
      Spectrum_ParsePoint(comm_state.last_data, comm_state.last_len);
    }
    else if ((comm_state.last_status == BOARD_COMM_OK) && (comm_state.last_cmd == BOARD_COMM_CMD_SWEEP_RESULT))
    {
      Spectrum_ParseResult(comm_state.last_data, comm_state.last_len);
    }
  }

  if ((now - display_last_refresh_tick) >= 250UL)
  {
    display_last_refresh_tick = now;
    Spectrum_RefreshLcd();
    LED0_TOGGLE();
  }
}

SpectrumDisplayState SpectrumDisplay_GetState(void)
{
  return display_state;
}
