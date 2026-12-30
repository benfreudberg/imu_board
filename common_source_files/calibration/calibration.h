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
    float mag0beta[6];
} CAL_Data_t;

extern const CAL_Data_t CAL_DEFAULTS;
extern uint8_t cal_acc_state;
extern uint8_t cal_mag_state;
extern volatile bool collect_mag_data_b;
extern volatile bool yaw_zero_request_b;

void CAL_ImuProcess(const int16_t IMU_raw[7]);
void CAL_Mag20BufferPush(int16_t MAG_raw[3]);
void CAL_AccStartStep(void);
void CAL_MagStartStep(void);
void CAL_SetYawZero(void);
void CAL_ReplaceInvalidData(CAL_Data_t *cal_data);
void CAL_StartAttitude(void);
void CAL_SaveLearnedData(void);

#endif /* CALIBRATION_H_ */
