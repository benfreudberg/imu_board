/*
 * initialize.c
 *
 *  Created on: Sep 29, 2020
 *      Author: Fongberg
 */

//#include "translation.h"
#include "global_variables.h"
#include "spi.h"
#include "tim.h"
#include "calibration.h"
#include "FM25L16B.h"
#include "leds.h"

void Init(void) {
  FM25.SPI_Bus = &hspi1;
  FM25.cs_port = CS_FRAM0_GPIO_Port;
  FM25.cs_pin  = CS_FRAM0_Pin;

  // calibration and mounting from memory
  CAL_Load();

  //imu initialization
  ICM0.SPI_Bus = &hspi1;
  ICM0.CS_Port = CS_ICM0_GPIO_Port;
  ICM0.CS_Pin = CS_ICM0_Pin;
  ICM0.AccSens = Accelerometer_8G;
  ICM0.GyroSens = Gyroscope_1000s;
  ICM0.GyroFilt = Gyroscope_176Hz;

  HAL_GPIO_WritePin(ICM0.CS_Port, ICM0.CS_Pin, GPIO_PIN_SET);

  HAL_Delay(100);
  while (ICM20602_Init(&ICM0, CAL_GetData()->acc0beta, CAL_GetData()->gyro0beta) != HAL_OK);


  //mmc initialization
  MMC0.SPI_Bus = &hspi1;
  MMC0.CS_Port = CS_MMC0_GPIO_Port;
  MMC0.CS_Pin = CS_MMC0_Pin;
  MMC0.ODR = ODR800;

  while (MMC5983MA_Init(&MMC0) != HAL_OK);



  //attitude filter initialization
  CAL_StartAttitude();

  //translation pid initialization
//  TRANS_initPID();


  //1 kHz interrupt timer initialization
  HAL_TIM_Base_Start_IT(&htim1);

  //blinking leds
  HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_1);
  HAL_TIMEx_PWMN_Start(&htim8, TIM_CHANNEL_2);
  HAL_TIMEx_PWMN_Start(&htim8, TIM_CHANNEL_3);
  LED_SetPWM(&led0, 1000, 127);
  LED_SetPWM(&led1, 100, 0);
  LED_SetPWM(&led2, 100, 0);
}
