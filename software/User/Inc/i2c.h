/**
  ******************************************************************************
  * @file    i2c.h
  * @author  LQ
  * @brief   I2C1 (I2C) header file. SDA=PA2, SCL=PA3, AF12.
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __I2C_H
#define __I2C_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Exported variables --------------------------------------------------------*/
extern I2C_HandleTypeDef hi2c1;

/* Exported functions --------------------------------------------------------*/
void MX_I2C1_Init(void);

#ifdef __cplusplus
}
#endif

#endif /* __I2C_H */

/************************ (C) COPYRIGHT Puya *****END OF FILE******************/
