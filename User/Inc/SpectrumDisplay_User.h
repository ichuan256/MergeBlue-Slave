#ifndef _SPECTRUM_DISPLAY_USER_H_
#define _SPECTRUM_DISPLAY_USER_H_

#include "stm32h7xx_hal.h"

#define SPECTRUM_DISPLAY_POINT_COUNT  201U
#define SPECTRUM_DISPLAY_RF_START_KHZ 80000UL
#define SPECTRUM_DISPLAY_STEP_KHZ     100UL

typedef struct {
  uint8_t mode;
  uint8_t state;
  uint32_t rf_khz;
  uint32_t lo_khz;
  uint16_t point_index;
  uint16_t amplitude_mv;
  uint16_t peak_index;
  uint16_t peak_amplitude_mv;
  uint8_t spur_count;
  uint8_t pll_locked;
  uint32_t rx_count;
  uint32_t error_count;
} SpectrumDisplayState;

void SpectrumDisplay_Init(void);
void SpectrumDisplay_Task(void);
SpectrumDisplayState SpectrumDisplay_GetState(void);

#endif
