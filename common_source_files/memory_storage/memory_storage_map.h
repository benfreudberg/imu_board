/*
 * memory_storage_map.h
 *
 *  Created on: Oct 23, 2020
 *      Author: Fongberg
 */

#ifndef MEMORY_STORAGE_MAP_H_
#define MEMORY_STORAGE_MAP_H_

#include "calibration.h"
#include "configuration.h"

#define MEMORY_START_ADDR     0x0
#define MEMORY_MAP            ((MEM_Storage_Map_t*)MEMORY_START_ADDR)
#define DATA_VERSION_CODE     (0x7ac69b55) //to be changed if the data structure changes

// offsets that the attitude filter has learned by itself. They have their own code, so that adding them didn't erase the rest
#define LEARNED_DATA_CODE     (0x3d5e71a9)

typedef struct _Learned_Data_t {
  uint32_t code;
  float gyro_offset[3];   // rad/s, in addition to the calibration
  float mag_offset[3];    // 1 = field strength, in addition to the calibration
  uint32_t checksum;
} Learned_Data_t;

typedef struct _MEM_Storage_Map_t {
  uint32_t data_version_code;
  CAL_Data_t cal_data;
  Config_Data_t config_data;
  Learned_Data_t learned_data;
} MEM_Storage_Map_t;

void MEM_WriteDataVersionCode(uint32_t *data_version_code);
void MEM_ReadDataVersionCode(uint32_t *data_version_code);

void MEM_WriteCalData(CAL_Data_t *cal_data);
void MEM_ReadCalData(CAL_Data_t *cal_data);
void MEM_WriteGyro0CalData(float gyro0beta[3]);
void MEM_WriteAcc0CalData(float acc0beta[6]);
void MEM_WriteMmc0CalData(float mag0beta[6]);

void MEM_WriteConfigData(Config_Data_t *config_data);
void MEM_ReadConfigData(Config_Data_t *config_data);

void MEM_WriteLearnedData(const float gyro_offset[3], const float mag_offset[3]);
bool MEM_ReadLearnedData(float gyro_offset[3], float mag_offset[3]);

#endif /* MEMORY_STORAGE_MAP_H_ */
