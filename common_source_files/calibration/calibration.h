/*
 * calibration.h
 *
 *  Created on: Oct 10, 2020
 *      Author: Fongberg
 */

#ifndef CALIBRATION_H_
#define CALIBRATION_H_

#include <stdint.h>
#include <stdbool.h>

typedef struct _CAL_Data_t {
    float acc0beta[6];
    float gyro0beta[3];
    float unused[6]; // was the magnetometer calibration, keeps the data behind it in its place
} CAL_Data_t;

extern const CAL_Data_t CAL_DEFAULTS;
extern uint8_t cal_acc_state;
extern volatile bool yaw_zero_request_b;

void CAL_ImuProcess(const int16_t IMU_raw[7]);
void CAL_AccStartStep(void);
void CAL_SetYawZero(void);
void CAL_ReplaceInvalidData(CAL_Data_t *cal_data);
void CAL_StartAttitude(void);

#endif /* CALIBRATION_H_ */
