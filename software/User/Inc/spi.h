/**
  ******************************************************************************
  * @file    spi.h
  * @author  LQ
  * @brief   SPI2 header file. SCK=PA0, MOSI=PA4, AF3.
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __SPI_H
#define __SPI_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Exported variables --------------------------------------------------------*/
extern SPI_HandleTypeDef hspi2;

/* Exported functions --------------------------------------------------------*/
void MX_SPI2_Init(void);

#ifdef __cplusplus
}
#endif

#endif /* __SPI_H */

/************************ (C) COPYRIGHT Puya *****END OF FILE******************/
