/*
 * attitude.c
 */

#include "attitude.h"
#include <math.h>
#include <string.h>

#define DEG (3.14159265f / 180)
#define N ATT_STATES
#define TH 0  // rotation error
#define GO 3  // gyro offset
#define MF 6  // magnetic field
#define MO 9  // magnetometer offset
#define VE 12 // velocity
#define GRAVITY 9.81f

#define CORRECT_EVERY 10   // samples per correction
#define START_SAMPLES 200
#define STILL_SAMPLES 500
#define STILL_PART 10      // samples. Averaged first, so that the noise of the sensor doesn't look like shaking
#define START_TIME 10      // s
#define PLACED_TIME 5      // s
#define OUTPUT_LARGE (0.5f*DEG)

const Att_Config_t ATT_DEFAULT_CONFIG = {
    .gyro_noise       = 0.01f * DEG,
    .gyro_scale_error = 0.005f,
    .gyro_offset_walk = 0.02f * DEG,
    .acc_noise        = 0.05f,
    .vel_noise        = 0.3f,
    .mag_noise        = 0.4f,
    .mag_start_noise  = 0.01f,
    .mag_field_walk   = 0.0003f,
    .mag_offset_walk  = 0.0001f,
    .mag_gate         = 0.1f,
    .mag_max_gyro_step   = 0.05f * DEG,
    .mag_max_offset_step = 0.1f,
    .mag_relearn_s    = 10,
    .still_noise      = 0.02f * DEG,
    .still_shake      = 2,
    .still_max_shake  = 2 * DEG,
    .still_max_rate   = 2 * DEG,
    .output_time      = 0.5f,
    .output_rate      = 0.05f * DEG,
    .output_turn_share = 0.05f,
};

static void q_mult(float r[4], const float a[4], const float b[4]) {
  float t[4] = {
      a[0]*b[0] - a[1]*b[1] - a[2]*b[2] - a[3]*b[3],
      a[0]*b[1] + a[1]*b[0] + a[2]*b[3] - a[3]*b[2],
      a[0]*b[2] - a[1]*b[3] + a[2]*b[0] + a[3]*b[1],
      a[0]*b[3] + a[1]*b[2] - a[2]*b[1] + a[3]*b[0]};
  memcpy(r, t, sizeof(t));
}

static void q_normalize(float q[4]) {
  // one Newton step is enough, the length is always very close to 1
  float s = 1.5f - 0.5f*(q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3]);
  for (int i = 0; i < 4; i++) q[i] *= s;
}

static void q_from_rotation(float q[4], const float v[3]) {
  float a2 = v[0]*v[0] + v[1]*v[1] + v[2]*v[2];
  float s = 0.5f - a2/48;
  q[0] = 1 - a2/8 + a2*a2/384;
  for (int i = 0; i < 3; i++) q[i + 1] = v[i]*s;
}

static void q_to_matrix(float R[3][3], const float q[4]) {
  float w = q[0], x = q[1], y = q[2], z = q[3];
  R[0][0] = 1 - 2*(y*y + z*z); R[0][1] = 2*(x*y - w*z);     R[0][2] = 2*(x*z + w*y);
  R[1][0] = 2*(x*y + w*z);     R[1][1] = 1 - 2*(x*x + z*z); R[1][2] = 2*(y*z - w*x);
  R[2][0] = 2*(x*z - w*y);     R[2][1] = 2*(y*z + w*x);     R[2][2] = 1 - 2*(x*x + y*y);
}

static void m_apply(float out[3], float R[3][3], const float v[3]) {
  float t[3];
  for (int i = 0; i < 3; i++) t[i] = R[i][0]*v[0] + R[i][1]*v[1] + R[i][2]*v[2];
  memcpy(out, t, sizeof(t));
}

static float length(const float v[3]) {
  return sqrtf(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
}

void ATT_Init(Attitude_t *att, const Att_Config_t *cfg, const float gyro_offset[3], float gyro_offset_sigma,
              const float mag_offset[3], float mag_offset_sigma) {
  memset(att, 0, sizeof(*att));
  att->cfg = *cfg;
  att->q[0] = 1;
  att->start_mag_sigma = mag_offset_sigma;
  for (int i = 0; i < 3; i++) {
    att->gyro_offset[i] = gyro_offset ? gyro_offset[i] : 0;
    att->mag_offset[i] = att->start_mag_offset[i] = mag_offset ? mag_offset[i] : 0;
    // the first tilt can be wrong by 10 degrees and more if the device is moving while it is plugged in,
    // the heading is defined by the first magnetometer readings
    att->P[TH + i][TH + i] = i < 2 ? 0.2f*0.2f : 0;
    att->P[GO + i][GO + i] = gyro_offset_sigma*gyro_offset_sigma;
    att->P[MO + i][MO + i] = mag_offset_sigma*mag_offset_sigma;
    if (i < 2) att->P[VE + i][VE + i] = 0.3f*0.3f;
  }
}

void ATT_Predict(Attitude_t *att, const float gyro[3], float dt) {
  float v[3], dq[4];
  for (int i = 0; i < 3; i++) v[i] = (gyro[i] - att->gyro_offset[i])*dt;
  q_from_rotation(dq, v);
  q_mult(att->q, att->q, dq);
  q_normalize(att->q);

  const Att_Config_t *c = &att->cfg;
  float left = length(att->pending);
  if (left > 0) {
    // large corrections, for example after switching on, are made faster so that they don't show up as drift later
    float large = left/OUTPUT_LARGE;
    float step = left*dt/c->output_time, limit = c->output_rate*(1 + large*large)*dt + c->output_turn_share*length(v);
    if (step > limit) step = limit;
    for (int i = 0; i < 3; i++) att->pending[i] *= 1 - step/left;
  }
}

void ATT_GetOutput(const Attitude_t *att, float q[4]) {
  float back[3] = {-att->pending[0], -att->pending[1], -att->pending[2]}, dq[4];
  q_from_rotation(dq, back);
  q_mult(q, dq, att->q);
  q_normalize(q);
}

void ATT_FinishYawCorrection(Attitude_t *att) {
  att->pending[2] = 0;
}

// makes 3 elements of the gain smaller if they would change the state by more than max
static void limit_step(float K[3], float residual, float max) {
  float step = length(K)*fabsf(residual);
  if (step > max) for (int i = 0; i < 3; i++) K[i] *= max/step;
}

// Applies one scalar measurement: residual = H*error + noise. h lists the non-zero elements of H.
// With mag_time (s since the last correction) the gain is limited for the magnetometer: it never changes the tilt and
// changes the offsets only slowly. The update of P is valid for any gain, so the uncertainty stays honest.
static void scalar_update(Attitude_t *att, float x[N], const float h[N], float residual, float variance, float mag_time) {
  float PH[N], K[N], S = variance;
  for (int i = 0; i < N; i++) {
    PH[i] = 0;
    for (int j = 0; j < N; j++) if (h[j] != 0) PH[i] += att->P[i][j]*h[j];
  }
  for (int j = 0; j < N; j++) if (h[j] != 0) { S += h[j]*PH[j]; residual -= h[j]*x[j]; }
  for (int i = 0; i < N; i++) K[i] = PH[i]/S;
  if (mag_time > 0) {
    K[TH] = K[TH + 1] = 0;
    limit_step(K + GO, residual, att->cfg.mag_max_gyro_step*mag_time);
    limit_step(K + MO, residual, att->cfg.mag_max_offset_step*mag_time);
  }
  for (int i = 0; i < N; i++) {
    x[i] += K[i]*residual;
    for (int j = 0; j <= i; j++) {
      float p = att->P[i][j] - K[i]*PH[j] - PH[i]*K[j] + S*K[i]*K[j];
      att->P[i][j] = att->P[j][i] = p;
    }
  }
}

static void apply_error(Attitude_t *att, const float x[N]) {
  float dq[4];
  q_from_rotation(dq, x + TH);
  q_mult(att->q, dq, att->q);
  q_normalize(att->q);
  for (int i = 0; i < 3; i++) {
    if (att->start_count >= START_SAMPLES) att->pending[i] += x[TH + i];
    att->gyro_offset[i] += x[GO + i];
    att->mag_field[i] += x[MF + i];
    att->mag_offset[i] += x[MO + i];
    if (i < 2) att->vel[i] += x[VE + i];
  }
}

static void start_field(Attitude_t *att, const float field[3]) {
  att->field_known = true;
  for (int i = 0; i < 3; i++) {
    att->mag_field[i] = field[i];
    for (int j = 0; j < N; j++) att->P[MF + i][j] = att->P[j][MF + i] = 0;
  }
  // The new field was seen through the current heading, tilt and offset, so it shares their errors:
  // field = R*(reading - offset) with R known up to the rotation error
  float R[3][3], J[3][N] = {{0}};
  q_to_matrix(R, att->q);
  J[0][TH + 1] = field[2];  J[0][TH + 2] = -field[1];
  J[1][TH + 0] = -field[2]; J[1][TH + 2] = field[0];
  J[2][TH + 0] = field[1];  J[2][TH + 1] = -field[0];
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) J[i][MO + j] = -R[i][j];
  float JP[3][N];
  for (int i = 0; i < 3; i++) for (int j = 0; j < N; j++) {
    JP[i][j] = 0;
    for (int k = 0; k < N; k++) JP[i][j] += J[i][k]*att->P[k][j];
  }
  for (int i = 0; i < 3; i++) for (int j = 0; j < N; j++) if (j < MF || j >= MF + 3) att->P[MF + i][j] = att->P[j][MF + i] = JP[i][j];
  // while the offset is still being learned, the heading can't be held as tightly
  float start_noise = att->cfg.mag_start_noise;
  if (att->P[MO][MO] + att->P[MO + 1][MO + 1] + att->P[MO + 2][MO + 2] > 3*0.1f*0.1f) start_noise = fmaxf(start_noise, 0.04f);
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
    float p = 0;
    for (int k = 0; k < N; k++) p += JP[i][k]*J[j][k];
    att->P[MF + i][MF + j] = p + (i == j ? start_noise*start_noise : 0);
  }
}

// attitude directly from the average of the first readings
static bool start_up(Attitude_t *att, const float acc[3], const float *mag) {
  if (att->start_count >= START_SAMPLES) return true;
  att->start_count++;
  for (int i = 0; i < 3; i++) att->start_acc[i] += acc[i];
  if (mag) {
    att->start_mag_count++;
    for (int i = 0; i < 3; i++) att->start_mag[i] += mag[i];
  }
  float *a = att->start_acc, len = length(a);
  if (len == 0) return false;
  // smallest rotation that turns the measured "up" into the z axis
  float up[3] = {a[0]/len, a[1]/len, a[2]/len};
  float q[4] = {1 + up[2], up[1], -up[0], 0};
  if (q[0] < 1e-3f) { q[0] = 0; q[1] = 1; q[2] = 0; }
  float s = 1/sqrtf(q[0]*q[0] + q[1]*q[1] + q[2]*q[2]);
  for (int i = 0; i < 3; i++) q[i] *= s;
  if (att->start_mag_count) {
    float R[3][3], m[3], f[3];
    for (int i = 0; i < 3; i++) m[i] = att->start_mag[i]/att->start_mag_count - att->mag_offset[i];
    q_to_matrix(R, q);
    m_apply(f, R, m);
    float yaw = atan2f(f[0], f[1]); // north = y axis
    float qz[4] = {cosf(yaw/2), 0, 0, sinf(yaw/2)};
    q_mult(q, qz, q);
    q_to_matrix(R, q);
    m_apply(f, R, m);
    memcpy(att->q, q, sizeof(q));
    start_field(att, f);
  } else {
    memcpy(att->q, q, sizeof(q));
  }
  return false;
}

// replaces 3 elements of the state by known values: they no longer depend on the others
static void set_state(Attitude_t *att, int first, float sigma) {
  for (int i = first; i < first + 3; i++) {
    for (int j = 0; j < N; j++) att->P[i][j] = att->P[j][i] = 0;
    att->P[i][i] = sigma*sigma;
  }
}

void ATT_SetGyroOffset(Attitude_t *att, const float offset[3], float sigma) {
  memcpy(att->gyro_offset, offset, sizeof(att->gyro_offset));
  set_state(att, GO, sigma);
}

static void set_mag_offset(Attitude_t *att, const float offset[3], float sigma) {
  memcpy(att->mag_offset, offset, sizeof(att->mag_offset));
  set_state(att, MO, sigma);
  // the field was measured with the old offset
  att->field_known = false;
}

void ATT_RelearnField(Attitude_t *att) {
  att->relearn_field = true;
  if (att->run_time < START_TIME) {
    // the device was probably still being plugged in and moved to its place, in a different field
    set_mag_offset(att, att->start_mag_offset, att->start_mag_sigma);
  }
}

static void find_stillness(Attitude_t *att, const float gyro[3], float dt, float x[N], bool *updated) {
  for (int i = 0; i < 3; i++) att->still_part[i] += gyro[i] - att->gyro_offset[i];
  att->still_time += dt;
  if (++att->still_count % STILL_PART != 0) return;
  for (int i = 0; i < 3; i++) {
    float w = att->still_part[i]/STILL_PART;
    att->still_sum[i] += w*STILL_PART;
    att->still_sum_sqr[i] += w*w*STILL_PART;
    att->still_part[i] = 0;
  }
  if (att->still_count < STILL_SAMPLES) return;
  const Att_Config_t *c = &att->cfg;
  float mean[3], shake = 0;
  bool still = true;
  for (int i = 0; i < 3; i++) {
    mean[i] = att->still_sum[i]/STILL_SAMPLES;
    float var = att->still_sum_sqr[i]/STILL_SAMPLES - mean[i]*mean[i];
    shake += var > 0 ? var : 0;
    // judged with and without the learned offset, otherwise a wrong one could never be corrected again
    float rate = fminf(fabsf(mean[i]), fabsf(mean[i] + att->gyro_offset[i]));
    if (rate > c->still_max_rate + 3*sqrtf(att->P[GO + i][GO + i])) still = false;
    att->still_sum[i] = att->still_sum_sqr[i] = 0;
  }
  shake = sqrtf(shake/3);
  if (shake > c->still_max_shake) still = false;
  if (still) {
    float sigma = c->still_noise + c->still_shake*shake;
    for (int i = 0; i < 3; i++) {
      float h[N] = {0};
      h[GO + i] = 1;
      scalar_update(att, x, h, mean[i], sigma*sigma, 0);
    }
    *updated = true;
  }
  att->still_count = 0;
  att->still_time = 0;
}

void ATT_Correct(Attitude_t *att, const float gyro[3], const float acc[3], const float *mag, float dt) {
  const Att_Config_t *c = &att->cfg;
  float x[N] = {0};
  bool updated = false;

  bool started = start_up(att, acc, mag);
  find_stillness(att, gyro, dt, x, &updated);
  if (!started) {
    if (updated) apply_error(att, x);
    return;
  }

  // collect the readings in world axes, that way they don't smear while the device turns
  float R[3][3], v[3], rate2 = 0;
  q_to_matrix(R, att->q);
  m_apply(v, R, acc);
  for (int i = 0; i < 3; i++) {
    float w = gyro[i] - att->gyro_offset[i];
    rate2 += w*w;
    att->acc_sum[i] += v[i];
    for (int j = 0; j < 3; j++) att->rot_dt[i][j] += R[i][j]*dt;
  }
  att->rate_sum += rate2;
  att->dt_sum += dt;
  att->count++;
  if (mag) {
    m_apply(v, R, mag);
    for (int i = 0; i < 3; i++) att->mag_sum[i] += v[i];
    att->mag_count++;
  }
  if (att->count < CORRECT_EVERY) {
    if (updated) apply_error(att, x);
    return;
  }

  // prediction of the uncertainty: rotation error -= R*dt * gyro offset error
  float T = att->dt_sum, n = att->count;
  if (att->run_time < START_TIME) {
    bool placed_b = att->run_time >= PLACED_TIME;
    att->run_time += T;
    // It was probably plugged in close to the PC and then moved to its place, so the field is learned again there
    if (!placed_b && att->run_time >= PLACED_TIME) ATT_RelearnField(att);
  }
  for (int i = 0; i < 3; i++) for (int j = 0; j < N; j++) {
    float d = 0;
    for (int k = 0; k < 3; k++) d += att->rot_dt[i][k]*att->P[GO + k][j];
    att->P[TH + i][j] -= d;
  }
  for (int i = 0; i < 3; i++) for (int j = 0; j < N; j++) {
    float d = 0;
    for (int k = 0; k < 3; k++) d += att->rot_dt[i][k]*att->P[j][GO + k];
    att->P[j][TH + i] -= d;
  }
  float turn = sqrtf(att->rate_sum/n)*T;
  float q_rot = c->gyro_noise*c->gyro_noise*T + c->gyro_scale_error*c->gyro_scale_error*turn*0.1f*sqrtf(att->rate_sum/n)*1.0f;
  for (int i = 0; i < 3; i++) {
    att->P[TH + i][TH + i] += q_rot;
    att->P[GO + i][GO + i] += c->gyro_offset_walk*c->gyro_offset_walk*T;
    att->P[MF + i][MF + i] += c->mag_field_walk*c->mag_field_walk*T;
    att->P[MO + i][MO + i] += c->mag_offset_walk*c->mag_offset_walk*T;
  }

  // accelerometer: horizontal acceleration is either real movement or a tilt error (which adds a part of gravity).
  // velocity error += G*T * tilt error
  float GT = GRAVITY*T, h[N] = {0};
  for (int j = 0; j < N; j++) {
    att->P[VE + 0][j] += GT*att->P[TH + 1][j];
    att->P[VE + 1][j] -= GT*att->P[TH + 0][j];
  }
  for (int j = 0; j < N; j++) {
    att->P[j][VE + 0] += GT*att->P[j][TH + 1];
    att->P[j][VE + 1] -= GT*att->P[j][TH + 0];
  }
  for (int i = 0; i < 2; i++) {
    att->vel[i] += att->acc_sum[i]/n*GT;
    att->P[VE + i][VE + i] += c->acc_noise*c->acc_noise*T;
  }
  for (int i = 0; i < 2; i++) {
    h[VE + i] = 1;
    scalar_update(att, x, h, -att->vel[i], c->vel_noise*c->vel_noise/T, 0);
    h[VE + i] = 0;
  }

  // magnetometer
  if (att->mag_count) {
    float r[3], mo[3];
    m_apply(mo, R, att->mag_offset);
    for (int i = 0; i < 3; i++) r[i] = att->mag_sum[i]/att->mag_count - mo[i] - att->mag_field[i];
    for (int i = 0; i < 3; i++) {
      float field = r[i] + att->mag_field[i];
      att->mag_recent[i] += (field - att->mag_recent[i])*(att->field_known ? T/0.5f : 1);
    }
    if (att->relearn_field || !att->field_known) {
      att->relearn_field = false;
      apply_error(att, x);
      memset(x, 0, sizeof(x));
      start_field(att, att->mag_recent);
      att->mag_bad_time = 0;
      for (int i = 0; i < 3; i++) r[i] = att->mag_sum[i]/att->mag_count - mo[i] - att->mag_field[i];
    }
    float *f = att->mag_field;
    float var = 0; // the gate widens while field and offset aren't known well
    for (int i = 0; i < 3; i++) var += att->P[MF + i][MF + i] + att->P[MO + i][MO + i];
    if (length(r) < c->mag_gate + 2*sqrtf(var)) {
      att->mag_bad_time = 0;
      for (int i = 0; i < 3; i++) {
        memset(h, 0, sizeof(h));
        if (i == 0) h[TH + 2] = f[1];
        if (i == 1) h[TH + 2] = -f[0];
        h[MF + i] = 1;
        for (int j = 0; j < 3; j++) h[MO + j] = R[i][j];
        scalar_update(att, x, h, r[i], c->mag_noise*c->mag_noise, T);
      }
    } else {
      att->mag_bad_time += T;
      if (att->mag_bad_time > c->mag_relearn_s) {
        // the field has been different for a long time: keep the heading and learn the new field
        float fnew[3];
        for (int i = 0; i < 3; i++) fnew[i] = att->mag_sum[i]/att->mag_count - mo[i];
        start_field(att, fnew);
        att->mag_bad_time = 0;
      }
    }
  }
  apply_error(att, x);

  att->count = att->mag_count = 0;
  att->dt_sum = att->rate_sum = 0;
  memset(att->rot_dt, 0, sizeof(att->rot_dt));
  memset(att->acc_sum, 0, sizeof(att->acc_sum));
  memset(att->mag_sum, 0, sizeof(att->mag_sum));
}
