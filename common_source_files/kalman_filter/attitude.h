/*
 * attitude.h
 *
 * Attitude filter: gyro integration corrected by accelerometer (tilt) and magnetometer (heading).
 * The attitude itself is a quaternion, the filter estimates a small 3-element rotation error of it,
 * together with the gyro offset, the local magnetic field and the magnetometer offset.
 */

#ifndef ATTITUDE_H_
#define ATTITUDE_H_

#include <stdbool.h>
#include <stdint.h>

#define ATT_STATES 14 // rotation error (world axes), gyro offset, magnetic field (world axes), magnetometer offset, velocity

typedef struct {
  float gyro_noise;        // rad/s/sqrt(Hz)
  float gyro_scale_error;  // part of the rate that is integrated wrongly
  float gyro_offset_walk;  // rad/s/sqrt(s)
  float acc_noise;         // m/s/sqrt(s), accelerometer errors
  float vel_noise;         // m/s*sqrt(s): the head doesn't go anywhere, so its velocity is 0 on average
  float mag_noise;         // for one 10 ms average, 1 = strength of the earth's field
  float mag_start_noise;   // error of a newly learned field, the heading is held relative to it
  float mag_field_walk;    // 1/sqrt(s)
  float mag_offset_walk;   // 1/sqrt(s)
  float mag_gate;          // largest accepted difference from the expected field
  // A changing field must not be mistaken for a sensor offset, so the magnetometer can only change these slowly:
  float mag_max_gyro_step;   // rad/s per s, gyro offset
  float mag_max_offset_step; // 1/s, magnetometer offset
  float mag_relearn_s;     // a different field is accepted as the new one after this time
  float still_noise;       // rad/s, how well the average of a still period shows the gyro offset
  float still_shake;       // part of the shaking (std. deviation) that is added to still_noise
  float still_max_shake;   // rad/s, more than this doesn't count as still
  float still_max_rate;    // rad/s, neither does a larger average rate
  // Corrections go into the output gradually, so that they can't be seen as steps:
  float output_time;       // s
  float output_rate;       // rad/s, largest speed while the head is still
  float output_turn_share; // plus this part of the rate the head turns with
} Att_Config_t;

typedef struct {
  Att_Config_t cfg;
  float q[4];              // turns sensor axes into world axes (z up)
  float pending[3];        // corrections that are in q, but not in the output yet (world axes, rad)
  float gyro_offset[3];    // rad/s
  float mag_field[3];      // world axes
  float mag_offset[3];     // sensor axes
  float vel[2];            // horizontal movement, m/s
  float P[ATT_STATES][ATT_STATES];
  // sums since the last correction
  int count, mag_count;
  float dt_sum, rot_dt[3][3], acc_sum[3], mag_sum[3], rate_sum;
  // stillness detection
  int still_count;
  float still_sum[3], still_sum_sqr[3], still_time;
  // start-up
  int start_count;
  float start_acc[3], start_mag[3];
  int start_mag_count;
  float mag_bad_time;
  float run_time;          // s, stops counting after START_TIME
  float start_mag_offset[3], start_mag_sigma;
  float mag_recent[3];     // field seen in the last second, world axes
  bool field_known;
  bool relearn_field;
} Attitude_t;

extern const Att_Config_t ATT_DEFAULT_CONFIG;

void ATT_Init(Attitude_t *att, const Att_Config_t *cfg, const float gyro_offset[3], float gyro_offset_sigma,
              const float mag_offset[3], float mag_offset_sigma);
void ATT_Predict(Attitude_t *att, const float gyro[3], float dt);          // fast, every sample
void ATT_Correct(Attitude_t *att, const float gyro[3], const float acc[3], const float *mag, float dt); // after ATT_Predict

void ATT_GetOutput(const Attitude_t *att, float q[4]);  // use this instead of q, it has no steps
void ATT_FinishYawCorrection(Attitude_t *att);          // for the moment the yaw is set to 0 anyway

void ATT_SetGyroOffset(Attitude_t *att, const float offset[3], float sigma);
void ATT_SetMagOffset(Attitude_t *att, const float offset[3], float sigma);
void ATT_RelearnField(Attitude_t *att); // takes the field at the current place as the new reference, the heading stays as it is

#endif /* ATTITUDE_H_ */
