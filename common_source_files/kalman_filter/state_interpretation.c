/*
 * state_interpretation.c
 *
 *  Created on: Oct 24, 2020
 *      Author: Fongberg
 */


#include "state_interpretation.h"
#include "math_functions.h"
#include "global_variables.h"
#include <math.h>

static uint16_t to_axis(float angle) {
  return (uint16_t)((angle / PI + 1) * 32767);
}

// The head turns to the side (yaw), then looks up (pitch), then tilts (roll). Head axes: x right, y forward, z up.
// The report waits for this, so it only uses float functions, the ones for double take 40 us each.
void STATE_QtoYPR(float q[4], uint16_t ypr[3]) {
  float q_state[4];
  quatProd(q_state, q0_yawzero, q);
  float w = q_state[0], x = q_state[1], y = q_state[2], z = q_state[3];

  // forward vector in the world
  float forward_x = 2*(x*y - w*z), forward_y = w*w - x*x + y*y - z*z, forward_z = 2*(y*z + w*x);
  // how much the right and the up vector point up
  float right_z = 2*(x*z - w*y), up_z = w*w - x*x - y*y + z*z;

  ypr[0] = to_axis(atan2f(-forward_x, forward_y));
  ypr[1] = to_axis(atan2f(forward_z, sqrtf(forward_x*forward_x + forward_y*forward_y)));
  ypr[2] = to_axis(atan2f(-right_z, up_z));
}
