#include "BoardComm_User.h"

static UART_HandleTypeDef *board_comm_uart = &huart1;
static uint8_t board_comm_rx_buf[BOARD_COMM_RX_BUF_SIZE];

static volatile uint8_t board_comm_pending = 0;
static volatile uint8_t board_comm_pending_cmd = 0;
static volatile uint8_t board_comm_pending_len = 0;
static volatile BoardComm_Status board_comm_pending_status = BOARD_COMM_OK;
static uint8_t board_comm_pending_data[BOARD_COMM_MAX_PAYLOAD];
static uint8_t board_comm_last_data[BOARD_COMM_MAX_PAYLOAD];
static volatile uint32_t board_comm_rx_count = 0;
static volatile uint32_t board_comm_error_count = 0;
static volatile uint8_t board_comm_key_pending = 0;
static volatile char board_comm_key_value = 0;

static uint8_t BoardComm_Checksum(uint8_t cmd, const uint8_t *data, uint8_t len)
{
  uint8_t checksum = cmd ^ len;

  for (uint8_t i = 0; i < len; i++)
  {
    checksum ^= data[i];
  }

  return checksum;
}

static BoardComm_Status BoardComm_ParseFrame(const uint8_t *frame, uint16_t size,
                                             uint8_t *cmd, const uint8_t **data, uint8_t *len)
{
  uint8_t checksum;

  if ((frame == 0) || (cmd == 0) || (data == 0) || (len == 0))
  {
    return BOARD_COMM_ERROR;
  }

  if (size < 5U)
  {
    return BOARD_COMM_LENGTH_ERROR;
  }

  if ((frame[0] != BOARD_COMM_HEAD1) || (frame[1] != BOARD_COMM_HEAD2))
  {
    return BOARD_COMM_ERROR;
  }

  if (frame[3] > BOARD_COMM_MAX_PAYLOAD)
  {
    return BOARD_COMM_LENGTH_ERROR;
  }

  if (size != ((uint16_t)frame[3] + 5U))
  {
    return BOARD_COMM_LENGTH_ERROR;
  }

  *cmd = frame[2];
  *len = frame[3];
  *data = &frame[4];

  checksum = BoardComm_Checksum(*cmd, *data, *len);
  if (checksum != frame[4U + *len])
  {
    return BOARD_COMM_CHECKSUM_ERROR;
  }

  return BOARD_COMM_OK;
}

void BoardComm_Init(void)
{
  board_comm_uart = &huart1;
  board_comm_pending = 0;
  board_comm_pending_cmd = 0;
  board_comm_pending_len = 0;
  board_comm_pending_status = BOARD_COMM_OK;
  board_comm_rx_count = 0;
  board_comm_error_count = 0;
}

BoardComm_Status BoardComm_StartReceiveToIdleIT(void)
{
  if (board_comm_uart == 0)
  {
    return BOARD_COMM_ERROR;
  }

  if (HAL_UARTEx_ReceiveToIdle_IT(board_comm_uart, board_comm_rx_buf, (uint16_t)sizeof(board_comm_rx_buf)) != HAL_OK)
  {
    return BOARD_COMM_ERROR;
  }

  return BOARD_COMM_OK;
}

BoardComm_Status BoardComm_StopReceiveIT(void)
{
  if (board_comm_uart == 0)
  {
    return BOARD_COMM_ERROR;
  }

  if (HAL_UART_AbortReceive_IT(board_comm_uart) != HAL_OK)
  {
    return BOARD_COMM_ERROR;
  }

  return BOARD_COMM_OK;
}

void BoardComm_HandleRxIdleEvent(UART_HandleTypeDef *huart, uint16_t size)
{
  uint8_t cmd = 0;
  uint8_t len = 0;
  const uint8_t *data = 0;
  BoardComm_Status status;

  if ((huart == 0) || (huart != board_comm_uart))
  {
    return;
  }

  status = BoardComm_ParseFrame(board_comm_rx_buf, size, &cmd, &data, &len);

  if (status == BOARD_COMM_OK)
  {
    if (len > BOARD_COMM_MAX_PAYLOAD)
    {
      len = BOARD_COMM_MAX_PAYLOAD;
    }

    for (uint8_t i = 0; i < len; i++)
    {
      board_comm_pending_data[i] = data[i];
      board_comm_last_data[i] = data[i];
    }

    for (uint8_t i = len; i < BOARD_COMM_MAX_PAYLOAD; i++)
    {
      board_comm_last_data[i] = 0;
    }

    if ((cmd == BOARD_COMM_CMD_KEYPAD) && (len == 1U))
    {
      board_comm_key_value = (char)data[0];
      board_comm_key_pending = 1;
    }

    board_comm_rx_count++;
  }
  else
  {
    board_comm_error_count++;
  }

  board_comm_pending_cmd = cmd;
  board_comm_pending_len = len;
  board_comm_pending_status = status;
  board_comm_pending = 1;

  (void)BoardComm_StartReceiveToIdleIT();
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
  BoardComm_HandleRxIdleEvent(huart, Size);
}

void BoardComm_ProcessTask(void)
{
  uint8_t cmd;
  uint8_t len;
  BoardComm_Status status;
  uint8_t error_payload[2];

  if (board_comm_pending == 0U)
  {
    return;
  }

  __disable_irq();
  cmd = board_comm_pending_cmd;
  len = board_comm_pending_len;
  status = board_comm_pending_status;
  board_comm_pending = 0;
  __enable_irq();

  if ((status == BOARD_COMM_OK) && (cmd == BOARD_COMM_CMD_PING))
  {
    static const uint8_t pong[] = { 'P', 'O', 'N', 'G' };
    (void)BoardComm_Send(BOARD_COMM_CMD_PONG, pong, (uint8_t)sizeof(pong));
  }
  else if ((status == BOARD_COMM_OK) && (cmd == BOARD_COMM_CMD_KEYPAD))
  {
    /* MergeBlack sends keypad events as CMD=0x10, LEN=1, DATA[0]=ASCII key. */
  }
  else if ((status == BOARD_COMM_OK) &&
           ((cmd == BOARD_COMM_CMD_SYS_STATUS) ||
            (cmd == BOARD_COMM_CMD_SWEEP_POINT) ||
            (cmd == BOARD_COMM_CMD_SWEEP_RESULT)))
  {
    /* SpectrumDisplay_User reads these frames from BoardComm_GetState(). */
  }
  else
  {
    error_payload[0] = cmd;
    error_payload[1] = (uint8_t)status;
    (void)BoardComm_Send(BOARD_COMM_CMD_ERROR, error_payload, (uint8_t)sizeof(error_payload));
  }

  (void)len;
}

BoardComm_Status BoardComm_Send(uint8_t cmd, const uint8_t *data, uint8_t len)
{
  uint8_t frame[BOARD_COMM_RX_BUF_SIZE];

  if (len > BOARD_COMM_MAX_PAYLOAD)
  {
    return BOARD_COMM_LENGTH_ERROR;
  }

  if ((len != 0U) && (data == 0))
  {
    return BOARD_COMM_ERROR;
  }

  frame[0] = BOARD_COMM_HEAD1;
  frame[1] = BOARD_COMM_HEAD2;
  frame[2] = cmd;
  frame[3] = len;

  for (uint8_t i = 0; i < len; i++)
  {
    frame[4 + i] = data[i];
  }

  frame[4 + len] = BoardComm_Checksum(cmd, data, len);

  if (HAL_UART_Transmit(board_comm_uart, frame, (uint16_t)(len + 5U), BOARD_COMM_TIMEOUT_MS) != HAL_OK)
  {
    return BOARD_COMM_TIMEOUT;
  }

  return BOARD_COMM_OK;
}

BoardComm_Status BoardComm_Ping(void)
{
  return BoardComm_Send(BOARD_COMM_CMD_PING, 0, 0);
}

BoardComm_State BoardComm_GetState(void)
{
  BoardComm_State state;

  __disable_irq();
  state.last_cmd = board_comm_pending_cmd;
  state.last_len = board_comm_pending_len;
  for (uint8_t i = 0; i < BOARD_COMM_MAX_PAYLOAD; i++)
  {
    state.last_data[i] = board_comm_last_data[i];
  }
  state.last_status = board_comm_pending_status;
  state.rx_count = board_comm_rx_count;
  state.error_count = board_comm_error_count;
  __enable_irq();

  return state;
}

uint8_t BoardComm_TakeKeypadKey(char *key)
{
  uint8_t has_key;

  if (key == 0)
  {
    return 0;
  }

  __disable_irq();
  has_key = board_comm_key_pending;
  if (has_key != 0U)
  {
    *key = (char)board_comm_key_value;
    board_comm_key_pending = 0;
  }
  __enable_irq();

  return has_key;
}

const char *BoardComm_StatusText(BoardComm_Status status)
{
  switch (status)
  {
    case BOARD_COMM_OK: return "OK";
    case BOARD_COMM_ERROR: return "ERR";
    case BOARD_COMM_TIMEOUT: return "TIMEOUT";
    case BOARD_COMM_LENGTH_ERROR: return "LEN ERR";
    case BOARD_COMM_CHECKSUM_ERROR: return "SUM ERR";
    default: return "UNKNOWN";
  }
}
