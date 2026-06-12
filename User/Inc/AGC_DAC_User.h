#ifndef _AGC_DAC_USER_H_
#define _AGC_DAC_USER_H_

#include "main.h"

#define AGC_DAC_VREF_MV             3151U//3290U
#define AGC_DAC_MAX_OUTPUT_MV       AGC_DAC_VREF_MV
#define AGC_DAC_RECOMMENDED_MIN_MV  100U
#define AGC_DAC_RECOMMENDED_MAX_MV  1000U

HAL_StatusTypeDef AGC_DAC_Init(void);
HAL_StatusTypeDef AGC_DAC_SetOutputMv(uint16_t mv);
uint16_t AGC_DAC_MvToCode(uint16_t mv);
uint16_t AGC_DAC_GetLastMv(void);
uint16_t AGC_DAC_GetLastCode(void);

#endif
