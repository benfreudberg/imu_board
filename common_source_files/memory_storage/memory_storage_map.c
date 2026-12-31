/*
 * memory_storage_map.c
 *
 *  Created on: Oct 23, 2020
 *      Author: Fongberg
 */

#include "memory_storage_map.h"
#include "global_variables.h"

void MEM_WriteDataVersionCode(uint32_t *data_version_code) {
  FM_WriteData(&FM25, (uint32_t) &(MEMORY_MAP->data_version_code), (uint8_t*) data_version_code, sizeof(uint32_t));
}

void MEM_ReadDataVersionCode(uint32_t *data_version_code) {
  FM_ReadData(&FM25, (uint32_t) &(MEMORY_MAP->data_version_code), (uint8_t*) data_version_code, sizeof(uint32_t));
}


void MEM_WriteCalData(CAL_Data_t *cal_data) {
  FM_WriteData(&FM25, (uint32_t) &(MEMORY_MAP->cal_data), (uint8_t*) cal_data, sizeof(CAL_Data_t));
}

void MEM_ReadCalData(CAL_Data_t *cal_data) {
  FM_ReadData(&FM25, (uint32_t) &(MEMORY_MAP->cal_data), (uint8_t*) cal_data, sizeof(CAL_Data_t));
}

