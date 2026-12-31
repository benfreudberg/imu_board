/*
 * primary_loop.c
 *
 *  Created on: Sep 29, 2020
 *      Author: Fongberg
 */

#include "attitude.h"
//#include "translation.h"
#include "calibration.h"
#include "math_functions.h"
#include "state_interpretation.h"
#include "head_tracker_usb_packet.h"
#include "global_variables.h"
#include "tim.h"
#include "usb_device.h"
#include "usbd_customhid.h"
//debug
#include "usart.h"

#define SAVE_LEARNED_DATA_MS  10000

volatile bool tim1_int = false;
static USB_TrackerPacket_t usb_packet = {UINT16_MAX/2, UINT16_MAX/2, UINT16_MAX/2, UINT16_MAX/2, UINT16_MAX/2, UINT16_MAX/2};

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {
  if (htim == &htim1) {
    tim1_int = true;
//    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, GPIO_PIN_SET);
  }
}

static void send_attitude(void) {
  // the filter works in the board's axes, turn them into the axes of the head
  float q0_base_rot_inv[4];
  quatConj(q0_base_rot_inv, q0_base_rot);

  bool zero_yaw_b = yaw_zero_request_b;
  if (zero_yaw_b) {
    yaw_zero_request_b = false;
    ATT_FinishYawCorrection(&att0);
  }
  float q_out[4];
  ATT_GetOutput(&att0, q_out);
  quatProd(q0, q_out, q0_base_rot_inv);

  if (zero_yaw_b) {
    CAL_SetYawZero();
    // the user looks at the screen now, so this is also the best place to learn the magnetic field
    ATT_RelearnField(&att0);
  }

  uint16_t ypr[3];
  STATE_QtoYPR(q0, ypr);
  usb_packet.yaw   = (uint16_t)ypr[0];
  usb_packet.pitch = (uint16_t)ypr[1];
  usb_packet.roll  = (uint16_t)ypr[2];
//  usb_packet.x =  (uint16_t)(translation_state[1][0] * (1<<15));
//  usb_packet.y =  (uint16_t)(translation_state[1][1] * (1<<15));
//  usb_packet.z =  (uint16_t)(translation_state[1][2] * (1<<15));
  USBD_CUSTOM_HID_SendReport(&hUsbDeviceFS, (uint8_t*)&usb_packet, sizeof(USB_TrackerPacket_t));
}

static void collect_data_and_run_filter(bool mmc_new_data_b, int time_ms) {
  float IMU0_floats[7], MMC0_floats[3];
  static int16_t IMU0_raw[7], MMC0_raw[3];

  //read imu and send the new attitude right away. Everything after that is slower and only makes small corrections
  ICM20602_Read(&ICM0, IMU0_floats, IMU0_raw);
  ATT_Predict(&att0, IMU0_floats + 4, dt);
  send_attitude();

  CAL_ImuProcess(IMU0_raw);

  //read mag
  if (mmc_new_data_b) {
    MMC5983MA_Read(&MMC0, MMC0_floats, MMC0_raw);
  } else {
    MMC5983MA_Start(&MMC0);
  }

  ATT_Correct(&att0, IMU0_floats + 4, IMU0_floats, mmc_new_data_b ? MMC0_floats : NULL, dt);
  if (!is_number(att0.q[0])) {
    // should never happen, but if it does, start again instead of freezing
    CAL_StartAttitude();
  }

  if (mmc_new_data_b && collect_mag_data_b) {
    CAL_Mag20BufferPush(MMC0_raw);
  }

  //translation update
//  float gravity_g_q[4] = {0, 0, 0, 1};
//  float q_state[4];
//  quatProd(q_state, q0_yawzero, q0);
//  vectRot(ACC0_rotated_q, q_state, ACC0_rotated_q);
//  for (int i=0; i<3; i++) {
//    ACC0_rotated_q[i+1] -= gravity_g_q[i+1];
//  }
//  static bool do_translation_update = false;
//  if (!do_translation_update && time_ms > 990) {
//    do_translation_update = true;
//  }
//  if (do_translation_update) {
//    TRANS_update(translation_state, ACC0_rotated_q + 1, dt, q0);
////    float q_state_inv[4], q0_base_rot_inv[4];
////    quatConj(q_state_inv, q0);
////    quatConj(q0_base_rot_inv, q0_base_rot);
////    vectRot(ACC0_rotated_q, q_state_inv, ACC0_rotated_q);
////    vectRot(ACC0_rotated_q, q0_base_rot_inv, ACC0_rotated_q);
////    for (int i=0; i<3; i++) {
////      ICM0.accbeta[i] += ACC0_rotated_q[i + 1]/2000 / ICM0.accbeta[i + 3];
////    }
//  }

  //debug data
#define DEBUG_BUFFER_LENGTH   100
  static int16_t buffer[2][DEBUG_BUFFER_LENGTH][9];
  static bool buffer_bool = 0;

  for (int i = 0; i < 3; i++) {
    buffer[buffer_bool][time_ms % DEBUG_BUFFER_LENGTH][i + 0] = IMU0_raw[i];
    buffer[buffer_bool][time_ms % DEBUG_BUFFER_LENGTH][i + 3] = IMU0_raw[i + 4];
    buffer[buffer_bool][time_ms % DEBUG_BUFFER_LENGTH][i + 6] = MMC0_raw[i];
  }
  if (time_ms % DEBUG_BUFFER_LENGTH == DEBUG_BUFFER_LENGTH - 5) {
    static uint64_t sync_marker = 0x0123456789abcdef;
    HAL_UART_Transmit_DMA(&huart1, (uint8_t*)(&sync_marker), sizeof(sync_marker));
  }
  if (time_ms % DEBUG_BUFFER_LENGTH == DEBUG_BUFFER_LENGTH - 1) {
    HAL_UART_Transmit_DMA(&huart1, (uint8_t*)(&(buffer[buffer_bool][0][0])), sizeof(buffer)/2);
    buffer_bool = !buffer_bool;
  }
  //end debug data
}


void primary_loop(void) {
  static bool mmc_new_data_b = true;
  static int time_ms = 0;
  static int save_timer_ms = 0;

  if (tim1_int) {
    tim1_int = false;
    mmc_new_data_b = !mmc_new_data_b;
//    mmc_new_data_b = false;

    collect_data_and_run_filter(mmc_new_data_b, time_ms);

    // the memory shares the bus with the sensors, which is free when no mag measurement has just been started
    save_timer_ms++;
    if (save_timer_ms >= SAVE_LEARNED_DATA_MS && mmc_new_data_b) {
      save_timer_ms = 0;
      CAL_SaveLearnedData();
    }

    time_ms++;
    time_ms %= 1000;
//    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, GPIO_PIN_RESET);
  }
}
