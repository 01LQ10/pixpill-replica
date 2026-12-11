/**
  ******************************************************************************
  * @file    i2c.c
  * @author  LQ
  * @brief   I2C1 (I2C) driver.
  *          Pin mapping: SDA = PA2 (AF12), SCL = PA3 (AF12).
  *          Structure follows the STM32CubeMX "i2c.c" convention:
  *            - MX_I2C1_Init()
  *            - HAL_I2C_MspInit() / HAL_I2C_MspDeInit()
  *          Default speed: 100 kHz standard mode.
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "i2c.h"

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c1;

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
void MX_I2C1_Init(void)
{
  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;              /* 100 kHz standard mode */
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    APP_ErrorHandler();
  }
  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
}

/**
  * @brief I2C1 MSP Initialization
  * @param hi2c I2C handle
  * @retval None
  */
void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  if (hi2c->Instance == I2C1)
  {
    /* USER CODE BEGIN I2C1_MspInit 0 */

    /* USER CODE END I2C1_MspInit 0 */

    /* Peripheral clock enable */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_I2C_CLK_ENABLE();

    /**I2C1 GPIO Configuration
    PA2     ------> I2C1_SDA
    PA3     ------> I2C1_SCL
    */
    GPIO_InitStruct.Pin = GPIO_PIN_2 | GPIO_PIN_3;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;       /* Open-drain mode */
    GPIO_InitStruct.Pull = GPIO_PULLUP;           /* Pull-up */
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF12_I2C;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* USER CODE BEGIN I2C1_MspInit 1 */

    /* USER CODE END I2C1_MspInit 1 */
  }
}

/**
  * @brief I2C1 MSP De-Initialization
  * @param hi2c I2C handle
  * @retval None
  */
void HAL_I2C_MspDeInit(I2C_HandleTypeDef *hi2c)
{
  if (hi2c->Instance == I2C1)
  {
    /* USER CODE BEGIN I2C1_MspDeInit 0 */

    /* USER CODE END I2C1_MspDeInit 0 */

    /* Peripheral clock disable */
    __HAL_RCC_I2C_CLK_DISABLE();

    /**I2C1 GPIO Configuration
    PA2     ------> I2C1_SDA
    PA3     ------> I2C1_SCL
    */
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_2 | GPIO_PIN_3);

    /* USER CODE BEGIN I2C1_MspDeInit 1 */

    /* USER CODE END I2C1_MspDeInit 1 */
  }
}

/************************ (C) COPYRIGHT Puya *****END OF FILE******************/
