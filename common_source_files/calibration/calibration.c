/*
 * calibration.c
 *
 *  Created on: Oct 10, 2020
 *      Author: Fongberg
 */

#include "global_variables.h"
#include "math_functions.h"
#include "memory_storage_map.h"
#include "leds.h"
#include "main.h"
#include <string.h>

// acc/gyro data is only collected once the buttons have been let go for this long, so that pressing them can't disturb it
#define IMU_SETTLE_MS     1000
// each face is measured for 20 blocks of 100 ms, every block is averaged
#define IMU_BLOCKS        20
#define IMU_BLOCK_MS      100
// largest differences (raw readings) while the device counts as still. If exceeded, the measurement starts over
#define GYRO_STILL_RAW    100 // 3 deg/s, for the face that sets the gyro offset
#define GYRO_STEADY_RAW   500 // 15 deg/s, for the other faces, which may be hand-held
#define ACC_STILL_RAW     400 // 0.1 g

// a calibration is rejected if its readings are further than this from a perfect sphere (rms)
#define ACC_MAX_FIT_ERROR 0.02
#define MAG_MAX_FIT_ERROR 0.1

/* Default values in case there's nothing (valid) in memory, also the starting point for the scale in every calibration.
 *
 * These defaults are designed to give a reading magnitude of 1g for acc
 * and 1m for mag. m is a made-up constant for local magnetic field strength.
 * In my case, it is 47uT, however, this value can range from 25uT up to 65uT
 * depending on where on earth you are. Running the calibration routine sets
 * the numbers to be correct for your particular sensors and environment.
 */
const CAL_Data_t CAL_DEFAULTS = {
    .acc0beta  = {0, 0, 0,
        2.4414e-004, 2.4414e-004, 2.4414e-004},
    .gyro0beta = {0, 0, 0},
    .mag0beta  = {0, 0, 0,
        0.000517, 0.000517, 0.000517},
};

typedef enum {
  IMU_CAPTURE_IDLE = 0,
  IMU_CAPTURE_SETTLE,
  IMU_CAPTURE_COLLECT,
} IMU_Capture_State_t;

static volatile IMU_Capture_State_t imu_capture_state = IMU_CAPTURE_IDLE;
static float acc_blocks[IMU_BLOCKS][3];
static float gyro_mean[3];

uint8_t cal_acc_state = 0;
uint8_t cal_mag_state = 0;
volatile bool collect_mag_data_b = false;
volatile bool yaw_zero_request_b = false;

static void cal_failed() {
  LED_SetPWM(&led0, 200, 127);
  LED_SetPWM(&led1, 200, 127);
  LED_SetPWM(&led2, 200, 127);
  while(1);
}

// comparisons with NaN are always false, so a failed fit has to be caught with is_number()
static bool in_range(float x, float lowest, float highest) {
  return is_number(x) && x >= lowest && x <= highest;
}

static bool offset_scale_valid(const float beta[6], float max_offset, float min_scale, float max_scale) {
  for (int i = 0; i<3; i++) {
    if (!in_range(beta[i], -max_offset, max_offset)) return false;
    if (!in_range(beta[i+3], min_scale, max_scale)) return false;
  }
  return true;
}

static bool acc_valid(const float beta[6]) {
  return offset_scale_valid(beta, 1000, 2.4e-4, 2.5e-4);
}

static bool mag_valid(const float beta[6]) {
  // magnets in a headset can add an offset as large as the earth's field (about 2000)
  return offset_scale_valid(beta, 4000, 0.00035, 0.001);
}

static bool gyro_valid(const float beta[3]) {
  for (int i = 0; i<3; i++) {
    if (!in_range(beta[i], -0.1, 0.1)) return false;
  }
  return true;
}

// older firmware could save a failed calibration, use the defaults instead
void CAL_ReplaceInvalidData(CAL_Data_t *cal_data) {
  if (!acc_valid(cal_data->acc0beta))   memcpy(cal_data->acc0beta,  CAL_DEFAULTS.acc0beta,  sizeof(cal_data->acc0beta));
  if (!gyro_valid(cal_data->gyro0beta)) memcpy(cal_data->gyro0beta, CAL_DEFAULTS.gyro0beta, sizeof(cal_data->gyro0beta));
  if (!mag_valid(cal_data->mag0beta))   memcpy(cal_data->mag0beta,  CAL_DEFAULTS.mag0beta,  sizeof(cal_data->mag0beta));
}

// The fit only finds large offsets if it starts close to them. With all 6 faces measured, the middle of each axis is close.
static void fit_offset_scale(const float32_t data[360], const float default_beta[6], float beta[6]) {
  for (int j = 0; j < 3; j++) {
    float lowest = data[j], highest = data[j];
    for (int i = 1; i < 120; i++) {
      if (data[i*3 + j] < lowest)  lowest  = data[i*3 + j];
      if (data[i*3 + j] > highest) highest = data[i*3 + j];
    }
    beta[j] = (lowest + highest) / 2;
    beta[j + 3] = default_beta[j + 3];
  }
  GaussNewton(data, beta);
}

// starts the attitude filter with the offsets it learned last time
void CAL_StartAttitude(void) {
  float gyro_offset[3] = {0}, mag_offset[3] = {0};
  bool known_b = MEM_ReadLearnedData(gyro_offset, mag_offset);
  for (int i = 0; i < 3; i++) {
    if (!in_range(gyro_offset[i], -0.1, 0.1) || !in_range(mag_offset[i], -4, 4)) known_b = false;
  }
  if (known_b) {
    ATT_Init(&att0, &ATT_DEFAULT_CONFIG, gyro_offset, 0.3/180*PI, mag_offset, 0.05);
  } else {
    ATT_Init(&att0, &ATT_DEFAULT_CONFIG, NULL, 2.0/180*PI, NULL, 1);
  }
}

// called about every 10 s from the main loop while no sensor is being read. The memory doesn't wear out.
void CAL_SaveLearnedData(void) {
  if (ATT_OffsetsKnown(&att0)) {
    MEM_WriteLearnedData(att0.gyro_offset, att0.mag_offset);
  }
}

static void cal_gyro(const float mean_raw[3], ICM20602* ICM) {
  for (int j = 0; j < 3; j++) {
    ICM->gyrobeta[j] = mean_raw[j] / 32768 * GYROSENS[ICM->GyroSens] / 180 * PI;
  }
}

static bool check_rot_since_last_data(float qa[4], float qb[4]) {
  bool ret_val = false;
  float q_rel[4];
  rel_rot(q_rel, qa, qb);
  float ang = 2*acos_nv(q_rel[0]);
  if (ang > 0.3307) ret_val = true;
  return ret_val;
}

static void CAL_AccStep(void) {
  static float32_t dataset0_f32[360];

  LED_SetPWM(&led1, 1000, 0xff * (cal_acc_state + 1) / 6);

  for (int i = 0; i<IMU_BLOCKS; i++) {
    for (int j = 0; j<3; j++) {
      dataset0_f32[i*3+j+(cal_acc_state*60)] = acc_blocks[i][j];
    }
  }
  if (cal_acc_state == 0) {
    cal_gyro(gyro_mean, &ICM0);

    if (!gyro_valid(ICM0.gyrobeta)) {
      cal_failed();
    } else {
      MEM_WriteGyro0CalData(ICM0.gyrobeta);
      // the filter's own offset comes on top of the calibration, so it starts from 0 again
      const float zero[3] = {0};
      ATT_SetGyroOffset(&att0, zero, 0.05/180*PI);
      MEM_WriteLearnedData(att0.gyro_offset, att0.mag_offset);
    }
  }
  if (cal_acc_state == 5) {
//    HAL_TIM_PWM_Stop(&htim4, TIM_CHANNEL_2);
    float beta[6];
    fit_offset_scale(dataset0_f32, CAL_DEFAULTS.acc0beta, beta);

    if (!acc_valid(beta) || GaussNewton_FitError(dataset0_f32, beta) > ACC_MAX_FIT_ERROR) {
      cal_failed();
    } else {
      memcpy(ICM0.accbeta, beta, sizeof(beta));
      MEM_WriteAcc0CalData(ICM0.accbeta);
    }
    LED_SetPWM(&led1, 1000, 0);
  }

  cal_acc_state++;
  cal_acc_state %= 6;
}

void CAL_MagStartStep(void) {
  LED_SetPWM(&led2, 1000, 0xff * (cal_mag_state + 1) / 6);
  collect_mag_data_b = true;
}

static void CAL_MagStep(void) {
  static int16_t dataset0[360];

  for (int i = 0; i<60; i++) {
    dataset0[i+(cal_mag_state*60)] = *(((int16_t*) mag0data20)+i);
  }

  if (cal_mag_state == 5) {
  static float32_t dataset0_f32[360];
    for (int i = 0; i < 360; i++) {
      dataset0_f32[i] = ((float32_t) dataset0[i]);
    }

    float beta[6];
    fit_offset_scale(dataset0_f32, CAL_DEFAULTS.mag0beta, beta);

    if (!mag_valid(beta) || GaussNewton_FitError(dataset0_f32, beta) > MAG_MAX_FIT_ERROR) {
      cal_failed();
    } else {
      memcpy(MMC0.beta, beta, sizeof(beta));
      MEM_WriteMmc0CalData(MMC0.beta);
      const float zero[3] = {0};
      ATT_SetMagOffset(&att0, zero, 0.05);
      MEM_WriteLearnedData(att0.gyro_offset, att0.mag_offset);
    }
    LED_SetPWM(&led2, 1000, 0);
  }

  cal_mag_state++;
  cal_mag_state %= 6;
}

// called from the button interrupt. The measurement itself is done by CAL_ImuProcess() in the main loop
void CAL_AccStartStep(void) {
  if (imu_capture_state == IMU_CAPTURE_IDLE) {
    imu_capture_state = IMU_CAPTURE_SETTLE;
  }
}

// called with every new imu reading (1 kHz)
void CAL_ImuProcess(const int16_t IMU_raw[7]) {
  static int time_ms = 0;
  static int32_t block_sum[3], gyro_sum[3];
  static int16_t lowest[6], highest[6];

  if (imu_capture_state == IMU_CAPTURE_IDLE) return;

  bool button_down_b = HAL_GPIO_ReadPin(BTN1_GPIO_Port, BTN1_Pin) || HAL_GPIO_ReadPin(BTN2_GPIO_Port, BTN2_Pin);

  if (imu_capture_state == IMU_CAPTURE_SETTLE) {
    LED_SetPWM(&led1, 100, 127);
    time_ms = button_down_b ? 0 : time_ms + 1;
    if (time_ms >= IMU_SETTLE_MS) {
      time_ms = 0;
      for (int j = 0; j < 3; j++) {
        block_sum[j] = 0;
        gyro_sum[j] = 0;
      }
      imu_capture_state = IMU_CAPTURE_COLLECT;
    }
    return;
  }

  int gyro_limit = (cal_acc_state == 0) ? GYRO_STILL_RAW : GYRO_STEADY_RAW;
  bool moved_b = button_down_b;
  for (int j = 0; j < 6; j++) {
    int16_t reading = (j < 3) ? IMU_raw[j] : IMU_raw[j + 1]; // skip the temperature
    if (time_ms == 0 || reading < lowest[j])  lowest[j]  = reading;
    if (time_ms == 0 || reading > highest[j]) highest[j] = reading;
    if (highest[j] - lowest[j] > ((j < 3) ? ACC_STILL_RAW : gyro_limit)) moved_b = true;
  }
  if (moved_b) {
    time_ms = 0;
    imu_capture_state = IMU_CAPTURE_SETTLE;
    return;
  }

  for (int j = 0; j < 3; j++) {
    block_sum[j] += IMU_raw[j];
    gyro_sum[j] += IMU_raw[4 + j];
  }
  time_ms++;
  if (time_ms % IMU_BLOCK_MS == 0) {
    for (int j = 0; j < 3; j++) {
      acc_blocks[time_ms/IMU_BLOCK_MS - 1][j] = (float) block_sum[j] / IMU_BLOCK_MS;
      block_sum[j] = 0;
    }
  }
  if (time_ms == IMU_BLOCKS*IMU_BLOCK_MS) {
    for (int j = 0; j < 3; j++) {
      gyro_mean[j] = (float) gyro_sum[j] / time_ms;
    }
    time_ms = 0;
    CAL_AccStep();
    imu_capture_state = IMU_CAPTURE_IDLE;
  }
}

void CAL_Mag20BufferPush(int16_t MAG_raw[3]) {
  static uint8_t mag_count = 0;
  static float q_last[4] = {1, 0, 0, 0};
  LED_SetPWM(&led2, 100, 127);

  bool save_mag_b = check_rot_since_last_data(q_last, q0);
  if (save_mag_b) {
    for (int i = 0; i<4; i++) {
      q_last[i] = q0[i];
    }
  }

  if (save_mag_b) {
    for (int i = 0; i < 3; i++) {
      mag0data20[mag_count][i] = MAG_raw[i];
    }
    mag_count++;
  }

  if (mag_count == 20) {
    mag_count = 0;
    collect_mag_data_b = false;
    LED_SetPWM(&led2, 1000, 0xff * (cal_mag_state + 1) / 6);
    CAL_MagStep();
  }
}


void CAL_SetYawZero(void) {
  float yaw, sin, cos;
  float q_v0[4] = {0, 0, 1, 0}; //forward vector
  vectRot(q_v0, q0, q_v0);
  yaw = atan2(-q_v0[1], q_v0[2]);
  sin_cos(yaw/2*180/PI, &sin, &cos);
  q0_yawzero[0] = cos;
  q0_yawzero[1] = 0;
  q0_yawzero[2] = 0;
  q0_yawzero[3] = -sin;
}
