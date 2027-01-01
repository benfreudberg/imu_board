/*
 * setup.c
 */

#include "setup.h"
#include "setup_protocol.h"
#include "usb_tracker.h"
#include "boot_flags.h"
#include "calibration.h"
#include "flash_store.h"
#include "global_variables.h"
#include "math_functions.h"
#include "main.h"
#include <string.h>

#define STATUS_SAMPLES    20    // 50 reports per second
#define STREAM_TIME       3000  // ms, the setup program has to ask again before that
#define START_TIME        10000 // ms, after that the firmware counts as working

extern const App_Info_t APP_INFO;

_Static_assert(STORE_START == FLASH_SETTINGS_START, "an update would erase the settings");

static int stream_time = 0;

static void restart(uint32_t request) {
  HAL_Delay(50); // lets the PC pick up the reply
  USB_Tracker_Disconnect();
  BOOT_REQUEST = request;
  HAL_Delay(100);
  NVIC_SystemReset();
}

static uint8_t to_result(CAL_Result_t result) {
  return result == CAL_OK ? RESULT_OK : result == CAL_INVALID ? RESULT_INVALID_DATA : RESULT_FAILED;
}

static void run_command(const Setup_Command_t *command) {
  Setup_Reply_t reply = {.type = SETUP_REPLY, .cmd = command->cmd, .number = command->number, .result = RESULT_OK};
  uint32_t request = BOOT_REQUEST_NONE;
  union {
    CAL_Sensors_t sensors;
    float f[5];
  } data;
  memcpy(&data, command->data, sizeof(data));

  switch (command->cmd) {
    case CMD_INFO : {
      Setup_Info_t info = {
        .protocol = SETUP_PROTOCOL_VERSION,
        .mode = MODE_FIRMWARE,
        .version = {APP_INFO.version[0], APP_INFO.version[1], APP_INFO.version[2]},
        .calibrated = CAL_IsCalibrated(),
        .mounting_set = CAL_IsMountingSet(),
        .app_start = FLASH_APP_START,
        .app_max_size = FLASH_APP_MAX_SIZE,
      };
      memcpy(reply.data, &info, sizeof(info));
      break;
    }
    case CMD_STREAM :
      stream_time = STREAM_TIME;
      break;
    case CMD_GET_SETTINGS : {
      const CAL_Data_t *saved = CAL_GetData();
      Setup_Settings_t settings;
      memcpy(settings.acc_offset, saved->sensors.acc0beta, sizeof(saved->sensors.acc0beta)); // offset and scale
      memcpy(settings.gyro_offset, saved->sensors.gyro0beta, sizeof(saved->sensors.gyro0beta));
      memcpy(settings.mounting, saved->mounting, sizeof(saved->mounting));
      memcpy(reply.data, &settings, sizeof(settings));
      break;
    }
    case CMD_SET_CALIBRATION :
      reply.result = to_result(CAL_SetCalibration(&data.sensors));
      break;
    case CMD_SET_MOUNTING :
      reply.result = to_result(CAL_SetMounting(data.f, data.f[4]));
      break;
    case CMD_CENTER :
      center_request_b = true;
      break;
    case CMD_RESET_SETTINGS :
      reply.result = to_result(CAL_Reset());
      break;
    case CMD_START_BOOTLOADER :
      request = BOOT_REQUEST_UPDATE;
      break;
    case CMD_START_DFU :
      request = BOOT_REQUEST_DFU;
      break;
    default :
      reply.result = RESULT_UNKNOWN_COMMAND;
  }

  // a status report can still be on its way
  uint32_t start = HAL_GetTick();
  while (!USB_Tracker_SendSetup(&reply) && HAL_GetTick() - start < 20);
  if (request != BOOT_REQUEST_NONE) restart(request);
}

static int16_t to_int16(float x) {
  return lroundf(x*32767);
}

static void collect_status(const int16_t IMU_raw[7]) {
  static Setup_Status_t status = {.type = SETUP_STATUS};
  static int32_t sum[6];
  static int16_t lowest[6], highest[6];
  static int count = 0;

  for (int i = 0; i < 6; i++) {
    int16_t reading = (i < 3) ? IMU_raw[i] : IMU_raw[i + 1]; // the temperature is in between
    if (count == 0) {
      sum[i] = 0;
      lowest[i] = highest[i] = reading;
    }
    sum[i] += reading;
    if (reading < lowest[i])  lowest[i]  = reading;
    if (reading > highest[i]) highest[i] = reading;
  }
  if (++count < STATUS_SAMPLES) return;

  status.number++;
  status.samples = count;
  for (int i = 0; i < 3; i++) {
    status.acc_mean[i]   = (float)sum[i]/count;
    status.acc_range[i]  = highest[i] - lowest[i];
    status.gyro_mean[i]  = (float)sum[i + 3]/count;
    status.gyro_range[i] = highest[i + 3] - lowest[i + 3];
  }
  status.temperature = IMU_raw[3];
  float q_board[4], q_head[4];
  ATT_GetOutput(&att0, q_board);
  quatProd(q_head, q0_yawzero, q0);
  for (int i = 0; i < 4; i++) {
    status.board[i] = to_int16(q_board[i]);
    status.head[i]  = to_int16(q_head[i]);
  }
  USB_Tracker_SendSetup(&status);
  count = 0;
}

void SETUP_Process(const int16_t IMU_raw[7]) {
  static int run_time = 0;

  BOOT_FeedWatchdog();
  if (run_time < START_TIME && ++run_time == START_TIME) BOOT_FAILED_STARTS = 0;

  const Setup_Command_t *command = USB_Tracker_GetCommand();
  if (command != NULL) {
    run_command(command);
    USB_Tracker_CommandDone();
  }
  if (stream_time > 0) {
    stream_time--;
    collect_status(IMU_raw);
  }
}
