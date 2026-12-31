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

typedef struct _CAL_Data_t {
    float acc0beta[6];  // offset (raw readings), scale (g per raw reading)
    float gyro0beta[3]; // rad/s
    float mounting[4];  // turns the board's axes into the head's axes (x right, y forward, z up)
    float unused[2];
} CAL_Data_t;

extern volatile bool center_request_b;

void CAL_Load(void);
const CAL_Data_t *CAL_GetData(void);
bool CAL_IsCalibrated(void);
bool CAL_IsMountingSet(void);

// these save the new values. false: the values can't be right and nothing was changed
bool CAL_SetCalibration(const float acc[6], const float gyro[3]);
bool CAL_SetMounting(const float q[4], float yaw);
void CAL_Reset(void);

void CAL_Center(void);
void CAL_StartAttitude(void);

#endif /* CALIBRATION_H_ */
