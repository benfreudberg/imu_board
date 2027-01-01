/*
 * calibration.c
 *
 *  Created on: Oct 10, 2020
 *      Author: Fongberg
 */

#include "global_variables.h"
#include "calibration.h"
#include "math_functions.h"
#include "flash_store.h"
#include "old_settings.h"
#include <string.h>

// The sensor's datasheet allows an offset of 0.04 g plus 0.001 g/deg C, and 1% of scale error plus 1.5% over temperature.
#define ACC_MAX_OFFSET      400 // raw readings, 0.1 g
#define ACC_SCALE           2.4414e-4
#define ACC_MAX_SCALE_ERROR 0.03
#define GYRO_MAX_OFFSET     0.1 // rad/s, 5.7 deg/s

// numbers of the entries in the flash memory. Don't use a number again for something else
#define STORE_SENSORS       1
#define STORE_MOUNTING      2

// Used when there's nothing (valid) in memory. The board lies flat with its top up and its buttons (face 3) forward.
static const CAL_Data_t CAL_DEFAULTS = {
    .sensors = {
        .acc0beta  = {0, 0, 0, ACC_SCALE, ACC_SCALE, ACC_SCALE},
        .gyro0beta = {0, 0, 0},
    },
    .mounting = {0.70710678, 0, 0, -0.70710678},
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
  memcpy(ICM0.accbeta, cal_data.sensors.acc0beta, sizeof(cal_data.sensors.acc0beta));
  memcpy(ICM0.gyrobeta, cal_data.sensors.gyro0beta, sizeof(cal_data.sensors.gyro0beta));
  memcpy(q0_base_rot, cal_data.mounting, sizeof(cal_data.mounting));
  vectNormalize(q0_base_rot, 4);
}

void CAL_Load(void) {
  STORE_Prepare();
  bool copy_b = false;
  if (!STORE_Read(STORE_MOUNTING, cal_data.mounting, sizeof(cal_data.mounting))) {
    memcpy(cal_data.mounting, CAL_DEFAULTS.mounting, sizeof(cal_data.mounting));
  }
  if (!STORE_Read(STORE_SENSORS, &cal_data.sensors, sizeof(cal_data.sensors))) {
    cal_data.sensors = CAL_DEFAULTS.sensors;
    copy_b = OLD_ReadSettings(&cal_data);
  }

  // older firmware could save a failed calibration, and had something else in the place of the mounting
  CAL_Sensors_t *sensors = &cal_data.sensors;
  if (!acc_valid(sensors->acc0beta))   memcpy(sensors->acc0beta,  CAL_DEFAULTS.sensors.acc0beta,  sizeof(sensors->acc0beta));
  if (!gyro_valid(sensors->gyro0beta)) memcpy(sensors->gyro0beta, CAL_DEFAULTS.sensors.gyro0beta, sizeof(sensors->gyro0beta));
  if (!mounting_valid(cal_data.mounting)) memcpy(cal_data.mounting, CAL_DEFAULTS.mounting, sizeof(cal_data.mounting));

  if (copy_b) {
    // the sensors come last: if this is interrupted, everything is copied again the next time
    STORE_Write(STORE_MOUNTING, cal_data.mounting, sizeof(cal_data.mounting));
    STORE_Write(STORE_SENSORS, &cal_data.sensors, sizeof(cal_data.sensors));
  }
  use_settings();
}

const CAL_Data_t *CAL_GetData(void) {
  return &cal_data;
}

bool CAL_IsCalibrated(void) {
  return memcmp(cal_data.sensors.acc0beta, CAL_DEFAULTS.sensors.acc0beta, sizeof(cal_data.sensors.acc0beta)) != 0;
}

bool CAL_IsMountingSet(void) {
  return memcmp(cal_data.mounting, CAL_DEFAULTS.mounting, sizeof(cal_data.mounting)) != 0;
}

CAL_Result_t CAL_SetCalibration(const CAL_Sensors_t *sensors) {
  if (!acc_valid(sensors->acc0beta) || !gyro_valid(sensors->gyro0beta)) return CAL_INVALID;
  if (!STORE_Write(STORE_SENSORS, sensors, sizeof(*sensors))) return CAL_NOT_SAVED;
  cal_data.sensors = *sensors;
  memcpy(ICM0.accbeta, sensors->acc0beta, sizeof(sensors->acc0beta));
  memcpy(ICM0.gyrobeta, sensors->gyro0beta, sizeof(sensors->gyro0beta));
  // the filter's own offset comes on top of the calibration, so it starts from 0 again
  const float zero[3] = {0};
  ATT_SetGyroOffset(&att0, zero, 0.05/180*PI);
  return CAL_OK;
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
CAL_Result_t CAL_SetMounting(const float q[4], float yaw) {
  if (!mounting_valid(q) || !in_range(yaw, -10, 10)) return CAL_INVALID;
  if (!STORE_Write(STORE_MOUNTING, q, sizeof(cal_data.mounting))) return CAL_NOT_SAVED;
  memcpy(cal_data.mounting, q, sizeof(cal_data.mounting));
  use_settings();
  set_yaw_zero(yaw);
  return CAL_OK;
}

CAL_Result_t CAL_Reset(void) {
  if (!STORE_Write(STORE_SENSORS, &CAL_DEFAULTS.sensors, sizeof(CAL_DEFAULTS.sensors)) ||
      !STORE_Write(STORE_MOUNTING, CAL_DEFAULTS.mounting, sizeof(CAL_DEFAULTS.mounting))) return CAL_NOT_SAVED;
  cal_data = CAL_DEFAULTS;
  use_settings();
  return CAL_OK;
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
