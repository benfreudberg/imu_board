/*
 * hal_ICM20602.c
 *
 *  Created on: April 16, 2018
 *      Author: Ben Freudberg
 */

#include "hal_ICM20602.h"
#include "spi_wrapper.h"
#include "math_functions.h"
#include <math.h>

const int GYROSENS[] = {250, 500, 1000, 2000};

// The sensor writes 8 gyro readings per ms into its FIFO, and all of them are used. With only one of them per ms, the
// noise between 500 Hz and 3281 Hz would turn into slow wandering of the attitude.
#define SAMPLES_PER_MS  8
#define SAMPLE_SIZE     8   // bytes: temperature and gyro
#define MAX_SAMPLES     32  // more than this is only there after a long break, for example while the settings are saved
#define RATE_AVERAGE    4000
#define MAX_EMPTY_READS 20

static int16_t to_int16(const uint8_t *reading) {
  return (int16_t) (reading[0] << 8 | reading[1]);
}

static void write_register(ICM20602* ICM, uint8_t reg, uint8_t value) {
  uint8_t aTxBuffer[2] = {reg, value};
  uint8_t aRxBuffer[2];
  HAL_GPIO_WritePin(ICM->CS_Port, ICM->CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(ICM->SPI_Bus, aTxBuffer, aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(ICM->CS_Port, ICM->CS_Pin, GPIO_PIN_SET);
}

static void read_registers(ICM20602* ICM, uint8_t reg, uint8_t *tx, uint8_t *rx, int count) {
  tx[0] = reg | SPIReadMask;
  HAL_GPIO_WritePin(ICM->CS_Port, ICM->CS_Pin, GPIO_PIN_RESET);
  SPI_TransmitReceive_DMA_Blocking(ICM->SPI_Bus, tx, rx, count + 1);
}

static void start_fifo(ICM20602* ICM) {
  write_register(ICM, FifoEnable_Reg, 0);
  write_register(ICM, UserControl_Reg, UserControl_ResetFifo);
  write_register(ICM, FifoEnable_Reg, FifoEnable_Setting);
}

HAL_StatusTypeDef ICM20602_Init(ICM20602* ICM, const float abeta[6], const float gbeta[3]) {
  SPI_HandleTypeDef* SPI_Bus = ICM->SPI_Bus;
  GPIO_TypeDef* CS_Port = ICM->CS_Port;
  uint16_t CS_Pin = ICM->CS_Pin;
  AccelerometerSensitivity AccSens = ICM->AccSens;
  GyroscopeSensitivity GyroSens = ICM->GyroSens;
  
  for (int i = 0; i<6; i++) {
	  ICM->accbeta[i] = abeta[i];
  }

  for (int i = 0; i<3; i++) {
	  ICM->gyrobeta[i] = gbeta[i];
  }

  uint8_t aTxBuffer[2] = {0};
  uint8_t aRxBuffer[2] = {0};
  
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 1, 5);
  
  
  aTxBuffer[0] = WhoAmI_Reg | SPIReadMask; //check WhoAmI
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_SET);
  if (aRxBuffer[1] != WhoAmI_Value) {
    return HAL_ERROR;
  }
  
  
  aTxBuffer[0] = I2CEnable_Reg;
  aTxBuffer[1] = I2C_Setting; //disable I2C
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_SET);
  
  aTxBuffer[0] = PwrMgmt1_Reg;
  aTxBuffer[1] = PwrMgmt1_Setting; //wake up device
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_SET);
  
  aTxBuffer[0] = PwrMgmt2_Reg;
  aTxBuffer[1] = PwrMgmt2_Setting; //enable everything
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_SET);
  
  aTxBuffer[0] = Config_Reg;
  aTxBuffer[1] = Config_Setting; //dlpf (for gyro)
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_SET);

  aTxBuffer[0] = AccConfig2_Reg;
  aTxBuffer[1] = Acc_Config2_Setting; //dlpf (for acc)
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_SET);
  
  aTxBuffer[0] = GyroConfig_Reg | SPIReadMask;
  aTxBuffer[1] = 0;
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_SET);
  aTxBuffer[0] = GyroConfig_Reg;
  aTxBuffer[1] = (aRxBuffer[1] & 0xE7) | (uint8_t)GyroSens << 3; //set Gyro FSR to GyroSens
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_SET);
  
  aTxBuffer[0] = AccConfig_Reg | SPIReadMask;
  aTxBuffer[1] = 0;
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_SET);
  aTxBuffer[0] = AccConfig_Reg;
  aTxBuffer[1] = (aRxBuffer[1] & 0xE7) | (uint8_t)AccSens << 3; //set Acc FSR to AccSens
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_RESET);
  HAL_SPI_TransmitReceive(SPI_Bus, (uint8_t*) &aTxBuffer, (uint8_t*) &aRxBuffer, 2, 5);
  HAL_GPIO_WritePin(CS_Port, CS_Pin, GPIO_PIN_SET);

  ICM->samples_per_read = SAMPLES_PER_MS;
  ICM->reads = 0;
  ICM->empty_reads = 0;
  start_fifo(ICM);

  return HAL_OK;
}


// The average rate since the last call, so that rate * 1 ms is exactly how far the device has turned
void ICM20602_ReadGyro(ICM20602* ICM, float gyro[3], int16_t IMU_raw[7]) {
  static uint8_t aTxBuffer[1 + MAX_SAMPLES*SAMPLE_SIZE] = {0};
  static uint8_t aRxBuffer[1 + MAX_SAMPLES*SAMPLE_SIZE];

  read_registers(ICM, FifoCount_Reg, aTxBuffer, aRxBuffer, 2);
  int samples = (aRxBuffer[1] << 8 | aRxBuffer[2])/SAMPLE_SIZE;

  if (samples > MAX_SAMPLES) {
    start_fifo(ICM); // and assume that the rate hasn't changed
  } else {
    int32_t sum[3] = {0};
    if (samples > 0) {
      read_registers(ICM, FifoData_Reg, aTxBuffer, aRxBuffer, samples*SAMPLE_SIZE);
      for (int n = 0; n < samples; n++) {
        const uint8_t *sample = aRxBuffer + 1 + n*SAMPLE_SIZE;
        for (int i = 0; i < 3; i++) sum[i] += to_int16(sample + 2 + 2*i);
      }
      ICM->temperature = to_int16(aRxBuffer + 1);
      ICM->empty_reads = 0;
    } else if (++ICM->empty_reads > MAX_EMPTY_READS) {
      // should never happen, maybe the sensor has lost its settings
      ICM20602_Init(ICM, ICM->accbeta, ICM->gyrobeta);
    }
    // the sensor's clock can be 1% off. Other numbers only mean that this call was early or late
    if (samples >= SAMPLES_PER_MS - 1 && samples <= SAMPLES_PER_MS + 1) {
      if (ICM->reads < RATE_AVERAGE) ICM->reads++;
      ICM->samples_per_read += (samples - ICM->samples_per_read)/ICM->reads;
    }
    for (int i = 0; i < 3; i++) ICM->gyro[i] = sum[i]/ICM->samples_per_read;
  }

  for (int i = 0; i < 3; i++) {
    // scale to rad/sec (from 250/500/1000/2000 deg/s) and then add offset
    gyro[i] = ICM->gyro[i] / 32768 * GYROSENS[ICM->GyroSens] / 180 * PI - ICM->gyrobeta[i];
    IMU_raw[i + 4] = lroundf(ICM->gyro[i]);
  }
  IMU_raw[3] = ICM->temperature;
}

void ICM20602_ReadAcc(ICM20602* ICM, float acc[3], int16_t IMU_raw[7]) {
  uint8_t aTxBuffer[7] = {0};
  uint8_t aRxBuffer[7];

  read_registers(ICM, FirstData_Reg, aTxBuffer, aRxBuffer, 6);
  for (int i = 0; i < 3; i++) {
    IMU_raw[i] = to_int16(aRxBuffer + 1 + 2*i);
    // add offset, multiply by scale -> output in g's
    acc[i] = (IMU_raw[i] - ICM->accbeta[i]) * ICM->accbeta[i + 3];
  }
}
