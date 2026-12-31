/*
 * calibration.c
 *
 *  Created on: Oct 10, 2020
 *      Author: Fongberg
 */

#include "global_variables.h"
#include "calibration.h"
#include "math_functions.h"
#include "memory_storage_map.h"
#include <string.h>

// The sensor's datasheet allows an offset of 0.04 g plus 0.001 g/deg C, and 1% of scale error plus 1.5% over temperature.
#define ACC_MAX_OFFSET      400 // raw readings, 0.1 g
#define ACC_SCALE           2.4414e-4
#define ACC_MAX_SCALE_ERROR 0.03
#define GYRO_MAX_OFFSET     0.1 // rad/s, 5.7 deg/s

// Used when there's nothing (valid) in memory. The board lies flat with its top up and its buttons (face 3) forward.
static const CAL_Data_t CAL_DEFAULTS = {
    .acc0beta  = {0, 0, 0, ACC_SCALE, ACC_SCALE, ACC_SCALE},
    .gyro0beta = {0, 0, 0},
    .mounting  = {0.70710678, 0, 0, -0.70710678},
};

static CAL_Data_t cal_data;

volatile bool center_request_b = false;

// comparisons with NaN are always false, so it has to be caught with is_number()
static bool in_range(float x, float lowest, float highest) {
  return is_number(x) && x >= lowest && x <= highest;
}

static bool acc_valid(const float beta[6]) {
  for (int i = 0; i<3; i++) {
    if (!in_range(beta[i], -ACC_MAX_OFFSET, ACC_MAX_OFFSET)) return false;
    if (!in_range(beta[i+3], ACC_SCALE*(1 - ACC_MAX_SCALE_ERROR), ACC_SCALE*(1 + ACC_MAX_SCALE_ERROR))) return false;
  }
  return true;
}

static bool gyro_valid(const float beta[3]) {
  for (int i = 0; i<3; i++) {
    if (!in_range(beta[i], -GYRO_MAX_OFFSET, GYRO_MAX_OFFSET)) return false;
  }
  return true;
}

static bool mounting_valid(const float q[4]) {
  float sum_sqrs = 0;
  for (int i = 0; i<4; i++) {
    if (!in_range(q[i], -1.01, 1.01)) return false;
    sum_sqrs += q[i]*q[i];
  }
  return in_range(sum_sqrs, 0.98, 1.02);
}

static void use_settings(void) {
  memcpy(ICM0.accbeta, cal_data.acc0beta, sizeof(cal_data.acc0beta));
  memcpy(ICM0.gyrobeta, cal_data.gyro0beta, sizeof(cal_data.gyro0beta));
  memcpy(q0_base_rot, cal_data.mounting, sizeof(cal_data.mounting));
  vectNormalize(q0_base_rot, 4);
}

void CAL_Load(void) {
  uint32_t data_version_code;
  MEM_ReadDataVersionCode(&data_version_code);
  if (data_version_code != DATA_VERSION_CODE) {
    CAL_Reset();
    data_version_code = DATA_VERSION_CODE;
    MEM_WriteDataVersionCode(&data_version_code);
    return;
  }
  MEM_ReadCalData(&cal_data);
  // older firmware could save a failed calibration, and had something else in the place of the mounting
  if (!acc_valid(cal_data.acc0beta))      memcpy(cal_data.acc0beta,  CAL_DEFAULTS.acc0beta,  sizeof(cal_data.acc0beta));
  if (!gyro_valid(cal_data.gyro0beta))    memcpy(cal_data.gyro0beta, CAL_DEFAULTS.gyro0beta, sizeof(cal_data.gyro0beta));
  if (!mounting_valid(cal_data.mounting)) memcpy(cal_data.mounting,  CAL_DEFAULTS.mounting,  sizeof(cal_data.mounting));
  use_settings();
}

const CAL_Data_t *CAL_GetData(void) {
  return &cal_data;
}

bool CAL_IsCalibrated(void) {
  return memcmp(cal_data.acc0beta, CAL_DEFAULTS.acc0beta, sizeof(cal_data.acc0beta)) != 0;
}

bool CAL_IsMountingSet(void) {
  return memcmp(cal_data.mounting, CAL_DEFAULTS.mounting, sizeof(cal_data.mounting)) != 0;
}

bool CAL_SetCalibration(const float acc[6], const float gyro[3]) {
  if (!acc_valid(acc) || !gyro_valid(gyro)) return false;
  memcpy(cal_data.acc0beta, acc, sizeof(cal_data.acc0beta));
  memcpy(cal_data.gyro0beta, gyro, sizeof(cal_data.gyro0beta));
  MEM_WriteCalData(&cal_data);
  memcpy(ICM0.accbeta, acc, sizeof(cal_data.acc0beta));
  memcpy(ICM0.gyrobeta, gyro, sizeof(cal_data.gyro0beta));
  // the filter's own offset comes on top of the calibration, so it starts from 0 again
  const float zero[3] = {0};
  ATT_SetGyroOffset(&att0, zero, 0.05/180*PI);
  return true;
}

static void set_yaw_zero(float yaw) {
  float sin, cos;
  sin_cos(yaw/2*180/PI, &sin, &cos);
  q0_yawzero[0] = cos;
  q0_yawzero[1] = 0;
  q0_yawzero[2] = 0;
  q0_yawzero[3] = -sin;
}

// yaw: direction in the filter's world axes that is straight ahead
bool CAL_SetMounting(const float q[4], float yaw) {
  if (!mounting_valid(q) || !in_range(yaw, -10, 10)) return false;
  memcpy(cal_data.mounting, q, sizeof(cal_data.mounting));
  MEM_WriteCalData(&cal_data);
  use_settings();
  set_yaw_zero(yaw);
  return true;
}

void CAL_Reset(void) {
  cal_data = CAL_DEFAULTS;
  MEM_WriteCalData(&cal_data);
  use_settings();
}

// The way the head looks now becomes straight ahead: yaw, pitch and roll are 0. For pitch and roll this corrects the
// mounting, because the device never sits in exactly the same way. It is not saved.
void CAL_Center(void) {
  float q[4], base_rot_inv[4], yaw;
  float forward[4] = {0, 0, 1, 0}, up[4] = {0, 0, 0, 1};
  ATT_GetOutput(&att0, q);
  quatConj(base_rot_inv, q0_base_rot);
  quatProd(q0, q, base_rot_inv);
  vectRot(forward, q0, forward);
  vectRot(up, q0, up);
  yaw = atan2(-forward[1], forward[2]);
  set_yaw_zero(yaw);
  if (up[3] > 0.5) { // more than 60 degrees can't be the mounting
    quatProd(q0_base_rot, q0_yawzero, q);
    vectNormalize(q0_base_rot, 4);
  }
}

// The filter learns the gyro and magnetometer offsets by itself after every start, nothing is saved while it runs
void CAL_StartAttitude(void) {
  // assumed errors: 1 deg/s after the gyro calibration, and 0.3 of the earth's field because the magnetometer's own offset
  // is measured at power-up and only parts on the board or magnets nearby are left
  ATT_Init(&att0, &ATT_DEFAULT_CONFIG, NULL, 1.0/180*PI, NULL, 0.3);
}
