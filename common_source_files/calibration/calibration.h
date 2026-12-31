/*
 * calibration.h
 *
 *  Created on: Oct 10, 2020
 *      Author: Fongberg
 *
 * Settings of the device: sensor calibration and mounting. The setup program on the PC measures and calculates them,
 * here they are only checked, used and saved.
 */

#ifndef CALIBRATION_H_
#define CALIBRATION_H_

#include <stdint.h>
#include <stdbool.h>

typedef struct _CAL_Sensors_t {
    float acc0beta[6];  // offset (raw readings), scale (g per raw reading)
    float gyro0beta[3]; // rad/s
} CAL_Sensors_t;

typedef struct _CAL_Data_t {
    CAL_Sensors_t sensors;
    float mounting[4];  // turns the board's axes into the head's axes (x right, y forward, z up)
} CAL_Data_t;

typedef enum {
  CAL_OK,
  CAL_INVALID,  // the values can't be right
  CAL_NOT_SAVED // the flash memory doesn't work
} CAL_Result_t;

extern volatile bool center_request_b;

void CAL_Load(void);
const CAL_Data_t *CAL_GetData(void);
bool CAL_IsCalibrated(void);
bool CAL_IsMountingSet(void);

// these save the new values. The old ones are used further if the result isn't CAL_OK
CAL_Result_t CAL_SetCalibration(const CAL_Sensors_t *sensors);
CAL_Result_t CAL_SetMounting(const float q[4], float yaw);
CAL_Result_t CAL_Reset(void);

void CAL_Center(void);
void CAL_StartAttitude(void);

#endif /* CALIBRATION_H_ */
