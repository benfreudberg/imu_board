/*
 * hal_ICM20602.h
 *
 *  Created on: April 16, 2018
 *      Author: Ben Freudberg
 */
#ifndef hal_ICM20602_h
#define hal_ICM20602_h

#include "spi_control.h"
#include "stm32g4xx_hal.h"
#include "stm32g4xx_hal_spi.h"

extern const int GYROSENS[];

//device registers
#define Config_Reg      26
#define GyroConfig_Reg  27
#define AccConfig_Reg   28
#define AccConfig2_Reg  29
#define FifoEnable_Reg  35
#define FirstData_Reg   59
#define UserControl_Reg 106
#define PwrMgmt1_Reg    107
#define PwrMgmt2_Reg    108
#define I2CEnable_Reg   112
#define FifoCount_Reg   114
#define FifoData_Reg    116
#define WhoAmI_Reg      117


//device parameters
// Both sensors use their fastest filters: the gyro 3281 Hz (0.2 ms late, 8000 readings per second), the accelerometer
// 1046 Hz (0.5 ms late). They have to be about equally late, otherwise fast turns look like a wrong tilt.
#define Config_Setting          7
#define Acc_Config2_Setting     8
#define PwrMgmt1_Setting        1
#define FifoEnable_Setting      0x10 // temperature and gyro
#define UserControl_ResetFifo   0x44
#define PwrMgmt2_Setting        0
#define I2C_Setting             64
#define WhoAmI_Value            18


typedef enum  {
  Accelerometer_2G  = 0x00, /*!< Range is +- 2G */
  Accelerometer_4G  = 0x01, /*!< Range is +- 4G */
  Accelerometer_8G  = 0x02, /*!< Range is +- 8G */
  Accelerometer_16G = 0x03 /*!< Range is +- 16G */
} AccelerometerSensitivity;

typedef enum {
  Gyroscope_250s  = 0x00,  /*!< Range is +- 250 degrees/s */
  Gyroscope_500s  = 0x01,  /*!< Range is +- 500 degrees/s */
  Gyroscope_1000s = 0x02, /*!< Range is +- 1000 degrees/s */
  Gyroscope_2000s = 0x03  /*!< Range is +- 2000 degrees/s */
} GyroscopeSensitivity;

typedef struct  {
  SPI_HandleTypeDef* SPI_Bus;
  GPIO_TypeDef* CS_Port;
  uint16_t CS_Pin;
  AccelerometerSensitivity AccSens;
  GyroscopeSensitivity GyroSens;
  float accbeta[6];
  float gyrobeta[3];
  float samples_per_read;  // measured, because the sensor has its own clock
  int reads;
  int empty_reads;
  float gyro[3];           // raw, average of the last read
  int16_t temperature;     // raw
} ICM20602;

//typedef struct  {
//    uint16_t x_acc;
//    uint16_t y_acc;
//    uint16_t z_acc;
//    uint16_t temp;
//    uint16_t x_gy;
//    uint16_t y_gy;
//    uint16_t z_gy;
//} IMU_data;

//typedef enum  {
//    ICM20602_Result_Ok = 0x00,          /*!< Everything OK */
//    ICM20602_Result_Error,              /*!< Unknown error */
//} ICM20602_Result;

HAL_StatusTypeDef ICM20602_Init(ICM20602* ICM, const float abeta[6], const float gbeta[3]);
// IMU_raw: accelerometer, temperature, gyro. Each function fills in its own part
void ICM20602_ReadGyro(ICM20602* ICM, float gyro[3], int16_t IMU_raw[7]); // once per ms
void ICM20602_ReadAcc(ICM20602* ICM, float acc[3], int16_t IMU_raw[7]);

#endif
