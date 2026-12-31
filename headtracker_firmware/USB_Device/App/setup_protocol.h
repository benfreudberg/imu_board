/*
 * setup_protocol.h
 *
 * What the setup program on the PC and the device say to each other. Used by the firmware and by the bootloader, the
 * PC side is in setup_program/Protocol.cs. Described in docs/setup_protocol.md.
 *
 * Every report has 64 bytes, numbers are little endian.
 */

#ifndef SETUP_PROTOCOL_H_
#define SETUP_PROTOCOL_H_

#include <stdint.h>

#define SETUP_PROTOCOL_VERSION  1
#define SETUP_REPORT_SIZE       64

// memory layout, the same as in the linker scripts
#define FLASH_BOOTLOADER_START  0x08000000U
#define FLASH_APP_START         0x08004000U
#define FLASH_SETTINGS_START    0x0801F000U // not used yet, reserved for the settings that are in the FRAM now
#define FLASH_APP_MAX_SIZE      (FLASH_SETTINGS_START - FLASH_APP_START)

// tells the bootloader and the setup program that this is firmware for this device
#define APP_INFO_OFFSET         0x1E0U      // behind the interrupt vectors
#define APP_INFO_MAGIC          0x48554D49U // "IMUH"
typedef struct {
  uint32_t magic;
  uint8_t  version[3]; // major, minor, patch
  uint8_t  protocol;
} App_Info_t;

// reports from the device: the first byte is the type
#define SETUP_STATUS            1 // Setup_Status_t, 50 per second while the PC asks for it
#define SETUP_REPLY             2 // Setup_Reply_t, one for each command

// commands from the PC
#define CMD_INFO                0x01 // reply: Setup_Info_t
// firmware only
#define CMD_STREAM              0x02 // send status reports for the next 3 seconds
#define CMD_GET_SETTINGS        0x03 // reply: Setup_Settings_t
#define CMD_SET_CALIBRATION     0x04 // float acc_offset[3], acc_scale[3], gyro_offset[3]. Saved
#define CMD_SET_MOUNTING        0x05 // float q[4], yaw. Saved, except for the yaw
#define CMD_CENTER              0x06 // where the head looks now is straight ahead. Not saved
#define CMD_RESET_SETTINGS      0x07 // back to the defaults. Saved
#define CMD_START_BOOTLOADER    0x10
#define CMD_START_DFU           0x11 // the DFU mode in the chip's ROM
// bootloader only
#define CMD_UPDATE_BEGIN        0x20 // uint32 size, uint32 crc. Erases the firmware
#define CMD_UPDATE_WRITE        0x21 // Setup_Write_t
#define CMD_UPDATE_FINISH       0x22 // checks everything and makes the new firmware valid
#define CMD_RESTART             0x23

// results
#define RESULT_OK               0
#define RESULT_UNKNOWN_COMMAND  1
#define RESULT_INVALID_DATA     2
#define RESULT_FAILED           3

#define MODE_FIRMWARE           1
#define MODE_BOOTLOADER         2

typedef struct __attribute__((packed)) {
  uint8_t cmd;
  uint8_t number; // comes back in the reply
  uint8_t data[SETUP_REPORT_SIZE - 2];
} Setup_Command_t;

typedef struct __attribute__((packed)) {
  uint8_t type;
  uint8_t cmd;
  uint8_t number;
  uint8_t result;
  uint8_t data[SETUP_REPORT_SIZE - 4];
} Setup_Reply_t;

typedef struct __attribute__((packed)) {
  uint8_t  protocol;
  uint8_t  mode;
  uint8_t  version[3];   // of the firmware, 0.0.0 if there is none
  uint8_t  calibrated;   // 1: there is a valid calibration that isn't the default
  uint8_t  mounting_set;
  uint8_t  reserved;
  uint32_t app_start;
  uint32_t app_max_size;
} Setup_Info_t;

typedef struct __attribute__((packed)) {
  float acc_offset[3];   // raw readings
  float acc_scale[3];    // g per raw reading
  float gyro_offset[3];  // rad/s
  float mounting[4];     // turns the board's axes into the head's axes (x right, y forward, z up)
} Setup_Settings_t;

typedef struct __attribute__((packed)) {
  uint8_t  type;
  uint8_t  number;
  uint16_t samples;      // readings in this report
  int16_t  board[4];     // attitude of the board, quaternion * 32767. World axes: z up, y to magnetic north
  int16_t  head[4];      // attitude of the head as it is sent to the game
  float    acc_mean[3];  // raw readings
  uint16_t acc_range[3]; // largest minus smallest
  float    gyro_mean[3];
  uint16_t gyro_range[3];
  int16_t  temperature;  // raw reading
  uint8_t  reserved[6];
} Setup_Status_t;

typedef struct __attribute__((packed)) {
  uint32_t offset;       // from FLASH_APP_START, has to be a multiple of 8 and to follow the last write
  uint8_t  size;         // a multiple of 8
  uint8_t  reserved;
  uint8_t  data[SETUP_REPORT_SIZE - 8];
} Setup_Write_t;

_Static_assert(sizeof(Setup_Command_t) == SETUP_REPORT_SIZE, "wrong size");
_Static_assert(sizeof(Setup_Reply_t) == SETUP_REPORT_SIZE, "wrong size");
_Static_assert(sizeof(Setup_Status_t) == SETUP_REPORT_SIZE, "wrong size");
_Static_assert(sizeof(Setup_Write_t) == SETUP_REPORT_SIZE - 2, "wrong size");

#endif /* SETUP_PROTOCOL_H_ */
