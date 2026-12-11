/**
  ******************************************************************************
  * @file    uart.c
  * @author  LQ
  * @brief   USART1 (UART) driver and printf retarget.
  *          Pin mapping: TX = PB6 (AF0), RX = PB7 (AF0).
  *          Structure follows the STM32CubeMX "usart.c" convention:
  *            - MX_USART1_UART_Init()
  *            - HAL_UART_MspInit() / HAL_UART_MspDeInit()
  *          printf/puts are remapped to USART1 via _write() (newlib-nano)
  *          and fputc().
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "uart.h"
#include <stdio.h>

/* Private variables ---------------------------------------------------------*/
UART_HandleTypeDef huart1;

/* USER CODE BEGIN 0 */

/**
  * @brief  Retarget fputc (direct fputc()/putchar() calls) to USART1.
  * @param  ch character to send
  * @param  f unused stdio stream
  * @retval the transmitted character
  */
int fputc(int ch, FILE *f)
{
  uint8_t data = (uint8_t)ch;
  (void)f;
  (void)HAL_UART_Transmit(&huart1, &data, 1U, HAL_MAX_DELAY);
  return ch;
}

/**
  * @brief  Retarget the newlib-nano _write() syscall to USART1.
  * @param  file unused file descriptor
  * @param  ptr  pointer to the data buffer
  * @param  len  number of bytes to send
  * @retval number of bytes sent, or -1 on failure
  */
int _write(int file, char *ptr, int len)
{
  (void)file;
  if (HAL_UART_Transmit(&huart1, (uint8_t *)ptr, (uint16_t)len, HAL_MAX_DELAY) == HAL_OK)
  {
    return len;
  }
  return -1;
}

/* USER CODE END 0 */

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
void MX_USART1_UART_Init(void)
{
  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    APP_ErrorHandler();
  }
  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
}

/**
  * @brief USART1 MSP Initialization
  * @param huart UART handle
  * @retval None
  */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  if (huart->Instance == USART1)
  {
    /* USER CODE BEGIN USART1_MspInit 0 */

    /* USER CODE END USART1_MspInit 0 */

    /* Peripheral clock enable */
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /**USART1 GPIO Configuration
    PB6     ------> USART1_TX
    PB7     ------> USART1_RX
    */
    GPIO_InitStruct.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF0_USART1;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* USART1 interrupt Init */
    HAL_NVIC_SetPriority(USART1_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);

    /* USER CODE BEGIN USART1_MspInit 1 */

    /* USER CODE END USART1_MspInit 1 */
  }
}

/**
  * @brief USART1 MSP De-Initialization
  * @param huart UART handle
  * @retval None
  */
void HAL_UART_MspDeInit(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    /* USER CODE BEGIN USART1_MspDeInit 0 */

    /* USER CODE END USART1_MspDeInit 0 */

    /* Peripheral clock disable */
    __HAL_RCC_USART1_CLK_DISABLE();

    /**USART1 GPIO Configuration
    PB6     ------> USART1_TX
    PB7     ------> USART1_RX
    */
    HAL_GPIO_DeInit(GPIOB, GPIO_PIN_6 | GPIO_PIN_7);

    HAL_NVIC_DisableIRQ(USART1_IRQn);

    /* USER CODE BEGIN USART1_MspDeInit 1 */

    /* USER CODE END USART1_MspDeInit 1 */
  }
}

/************************ (C) COPYRIGHT Puya *****END OF FILE******************/
