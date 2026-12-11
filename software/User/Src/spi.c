/**
 ******************************************************************************
 * @file    spi.c
 * @author  LQ
 * @brief   SPI2 driver.
 *          Pin mapping: SCK = PA0 (AF3), MOSI = PA4 (AF3). MISO/NSS unused.
 *          Structure follows the STM32CubeMX "spi.c" convention:
 *            - MX_SPI2_Init()
 *            - HAL_SPI_MspInit() / HAL_SPI_MspDeInit()
 *          Default: master, full-duplex config (MISO not wired), mode 0,
 *          8-bit, MSB first, software NSS, prescaler /8 (~6 MHz @48 MHz).
 ******************************************************************************
 */

/* Includes ------------------------------------------------------------------*/
#include "spi.h"

/* Private variables ---------------------------------------------------------*/
SPI_HandleTypeDef hspi2;

/**
 * @brief SPI2 Initialization Function
 * @param None
 * @retval None
 */
void MX_SPI2_Init(void)
{
  /* USER CODE BEGIN SPI2_Init 0 */

  /* USER CODE END SPI2_Init 0 */

  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_2LINES; /* MISO not wired, transmit only */
  hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;               /* SPI mode 0 */
  hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;                   /* data sampled on 1st (rising) edge */
  hspi2.Init.NSS = SPI_NSS_SOFT;                           /* no hardware CS */
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_8; /* ~6 MHz @48 MHz PCLK */
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.SlaveFastMode = SPI_SLAVE_FAST_MODE_DISABLE;
  if (HAL_SPI_Init(&hspi2) != HAL_OK)
  {
    APP_ErrorHandler();
  }
  /* USER CODE BEGIN SPI2_Init 1 */

  /* USER CODE END SPI2_Init 1 */
}

/**
 * @brief SPI2 MSP Initialization
 * @param hspi SPI handle
 * @retval None
 */
void HAL_SPI_MspInit(SPI_HandleTypeDef *hspi)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  if (hspi->Instance == SPI2)
  {
    /* USER CODE BEGIN SPI2_MspInit 0 */

    /* USER CODE END SPI2_MspInit 0 */

    /* Peripheral clock enable */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_SPI2_CLK_ENABLE();

    /**SPI2 GPIO Configuration
    PA0     ------> SPI2_SCK
    PA4     ------> SPI2_MOSI
    */
    GPIO_InitStruct.Pin = GPIO_PIN_0;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF0_SPI2;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_4;
    GPIO_InitStruct.Alternate = GPIO_AF2_SPI2;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* USER CODE BEGIN SPI2_MspInit 1 */

    /* USER CODE END SPI2_MspInit 1 */
  }
}

/**
 * @brief SPI2 MSP De-Initialization
 * @param hspi SPI handle
 * @retval None
 */
void HAL_SPI_MspDeInit(SPI_HandleTypeDef *hspi)
{
  if (hspi->Instance == SPI2)
  {
    /* USER CODE BEGIN SPI2_MspDeInit 0 */

    /* USER CODE END SPI2_MspDeInit 0 */

    /* Peripheral clock disable */
    __HAL_RCC_SPI2_CLK_DISABLE();

    /**SPI2 GPIO Configuration
    PA0     ------> SPI2_SCK
    PA4     ------> SPI2_MOSI
    */
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_0 | GPIO_PIN_4);

    /* USER CODE BEGIN SPI2_MspDeInit 1 */

    /* USER CODE END SPI2_MspDeInit 1 */
  }
}

/************************ (C) COPYRIGHT Puya *****END OF FILE******************/
