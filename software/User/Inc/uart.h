/**
  ******************************************************************************
  * @file    uart.h
  * @author  LQ
  * @brief   USART1 (UART) header file. TX=PB6, RX=PB7, AF0.
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __UART_H
#define __UART_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Exported variables --------------------------------------------------------*/
extern UART_HandleTypeDef huart1;

/* Exported functions --------------------------------------------------------*/
void MX_USART1_UART_Init(void);

#ifdef __cplusplus
}
#endif

#endif /* __UART_H */

/************************ (C) COPYRIGHT Puya *****END OF FILE******************/
