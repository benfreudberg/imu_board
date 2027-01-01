/*
 * usb_tracker.c
 */

#include "usb_tracker.h"
#include "usbd_core.h"
#include "usbd_ctlreq.h"
#include "usbd_desc.h"
#include <string.h>

#define EP_GAMEPAD_IN       0x81
#define EP_SETUP_IN         0x82
#define EP_SETUP_OUT        0x03

#define HID_DESCRIPTOR      0x21
#define HID_REPORT_DESC     0x22
#define HID_GET_IDLE        0x02
#define HID_GET_PROTOCOL    0x03
#define HID_SET_IDLE        0x0A
#define HID_SET_PROTOCOL    0x0B

#ifdef USB_SETUP_ONLY
#define NUM_INTERFACES      1
#define SETUP_INTERFACE     0
#define SERIAL_SUFFIX       'B'
#else
#define NUM_INTERFACES      2
#define GAMEPAD_INTERFACE   0
#define SETUP_INTERFACE     1
// Windows remembers the interfaces of each serial number. Older firmware only had one, so this has to be a new number.
#define SERIAL_SUFFIX       'T'
#endif

extern USBD_HandleTypeDef hUsbDeviceFS;

#ifndef USB_SETUP_ONLY
__ALIGN_BEGIN static uint8_t gamepad_report_desc[] __ALIGN_END = {
  0x05, 0x01,                    // USAGE_PAGE (Generic Desktop)
  0x09, 0x05,                    // USAGE (Game Pad)
  0xa1, 0x01,                    // COLLECTION (Application)
  0xa1, 0x00,                    //   COLLECTION (Physical)
  0x05, 0x01,                    //     USAGE_PAGE (Generic Desktop)
  0x09, 0x30,                    //     USAGE (X)
  0x09, 0x31,                    //     USAGE (Y)
  0x09, 0x32,                    //     USAGE (Z)
  0x09, 0x33,                    //     USAGE (Rx)
  0x09, 0x34,                    //     USAGE (Ry)
  0x09, 0x35,                    //     USAGE (Rz)
  0x15, 0x00,                    //     LOGICAL_MINIMUM (0)
  0x27, 0xff, 0xff, 0x00, 0x00,  //     LOGICAL_MAXIMUM (65535)
  0x75, 0x10,                    //     REPORT_SIZE (16)
  0x95, 0x06,                    //     REPORT_COUNT (6)
  0x81, 0x02,                    //     INPUT (Data,Var,Abs)
  0xc0,                          //   END_COLLECTION
  0xc0                           // END_COLLECTION
};
#endif

__ALIGN_BEGIN static uint8_t setup_report_desc[] __ALIGN_END = {
  0x06, 0x00, 0xff,              // USAGE_PAGE (Vendor Defined)
  0x09, 0x01,                    // USAGE (1)
  0xa1, 0x01,                    // COLLECTION (Application)
  0x15, 0x00,                    //   LOGICAL_MINIMUM (0)
  0x26, 0xff, 0x00,              //   LOGICAL_MAXIMUM (255)
  0x75, 0x08,                    //   REPORT_SIZE (8)
  0x95, SETUP_REPORT_SIZE,       //   REPORT_COUNT
  0x09, 0x02,                    //   USAGE (2)
  0x81, 0x02,                    //   INPUT (Data,Var,Abs)
  0x95, SETUP_REPORT_SIZE,       //   REPORT_COUNT
  0x09, 0x03,                    //   USAGE (3)
  0x91, 0x02,                    //   OUTPUT (Data,Var,Abs)
  0xc0                           // END_COLLECTION
};

#define INTERFACE_DESC(number, endpoints) \
  9, USB_DESC_TYPE_INTERFACE, number, 0, endpoints, 0x03 /* HID */, 0, 0, 0
#define HID_DESC(report_desc) \
  9, HID_DESCRIPTOR, 0x11, 0x01, 0, 1, HID_REPORT_DESC, sizeof(report_desc), 0
#define ENDPOINT_DESC(address, size) \
  7, USB_DESC_TYPE_ENDPOINT, address, USBD_EP_TYPE_INTR, size, 0, 1 /* ms */

#ifdef USB_SETUP_ONLY
#define CONFIG_DESC_SIZE (9 + 9 + 9 + 7 + 7)
#else
#define CONFIG_DESC_SIZE (9 + 9 + 9 + 7 + 9 + 9 + 7 + 7)
#endif

__ALIGN_BEGIN static uint8_t config_desc[] __ALIGN_END = {
  9, USB_DESC_TYPE_CONFIGURATION, CONFIG_DESC_SIZE, 0, NUM_INTERFACES, 1, 0,
  0x80, // powered by the bus
  50,   // 100 mA
#ifndef USB_SETUP_ONLY
  INTERFACE_DESC(GAMEPAD_INTERFACE, 1),
  HID_DESC(gamepad_report_desc),
  ENDPOINT_DESC(EP_GAMEPAD_IN, 32),
#endif
  INTERFACE_DESC(SETUP_INTERFACE, 2),
  HID_DESC(setup_report_desc),
  ENDPOINT_DESC(EP_SETUP_IN, SETUP_REPORT_SIZE),
  ENDPOINT_DESC(EP_SETUP_OUT, SETUP_REPORT_SIZE),
};
_Static_assert(sizeof(config_desc) == CONFIG_DESC_SIZE, "wrong size");

#ifndef USB_SETUP_ONLY
static volatile bool gamepad_busy = false;
static uint8_t gamepad_report[32];

// The PC collects one report per millisecond, but its clock is never exactly as fast as ours. If nothing is done about
// that, the main loop slowly drifts through the whole millisecond: the reports have to wait for up to 1 ms, and every
// second one is skipped for a while whenever the PC collects a report just when the next one is written. So TIM1, which
// starts the main loop, is adjusted until each report is ready a short time before the PC has collected it.
#define TIMER_PERIOD        1000 // us
#define WAIT_TARGET         100  // us. Has to be longer than all the small delays on both sides
#define WAIT_TOLERANCE      3
static volatile uint16_t report_time; // TIM1's counter when the report was ready

// takes effect after the current period
static void set_timer_period(int period) {
  TIM1->ARR = period - 1;
}

static void follow_pc(void) {
  int wait = (int)TIM1->CNT - report_time;
  if (wait < 0) wait += TIMER_PERIOD;
  // just missed it, and waited for the next time
  if (wait > TIMER_PERIOD - WAIT_TARGET) wait -= TIMER_PERIOD;

  if (wait > WAIT_TARGET + WAIT_TOLERANCE)      set_timer_period(TIMER_PERIOD + 1);
  else if (wait < WAIT_TARGET - WAIT_TOLERANCE) set_timer_period(TIMER_PERIOD - 1);
  else                                          set_timer_period(TIMER_PERIOD);
}
#endif
static volatile bool setup_busy = false;
static uint8_t setup_report[SETUP_REPORT_SIZE];
static volatile bool command_ready = false;
__ALIGN_BEGIN static uint8_t command[SETUP_REPORT_SIZE] __ALIGN_END;
static uint8_t idle_state[NUM_INTERFACES], protocol[NUM_INTERFACES];

static uint8_t class_init(USBD_HandleTypeDef *pdev, uint8_t cfgidx) {
  UNUSED(cfgidx);
#ifndef USB_SETUP_ONLY
  USBD_LL_OpenEP(pdev, EP_GAMEPAD_IN, USBD_EP_TYPE_INTR, 32);
  pdev->ep_in[EP_GAMEPAD_IN & 0xF].is_used = 1;
  gamepad_busy = false;
#endif
  USBD_LL_OpenEP(pdev, EP_SETUP_IN, USBD_EP_TYPE_INTR, SETUP_REPORT_SIZE);
  pdev->ep_in[EP_SETUP_IN & 0xF].is_used = 1;
  USBD_LL_OpenEP(pdev, EP_SETUP_OUT, USBD_EP_TYPE_INTR, SETUP_REPORT_SIZE);
  pdev->ep_out[EP_SETUP_OUT & 0xF].is_used = 1;
  setup_busy = false;
  command_ready = false;
  for (int i = 0; i < NUM_INTERFACES; i++) {
    idle_state[i] = 0;
    protocol[i] = 1;
  }
  USBD_LL_PrepareReceive(pdev, EP_SETUP_OUT, command, SETUP_REPORT_SIZE);
  return USBD_OK;
}

static uint8_t class_deinit(USBD_HandleTypeDef *pdev, uint8_t cfgidx) {
  UNUSED(cfgidx);
#ifndef USB_SETUP_ONLY
  USBD_LL_CloseEP(pdev, EP_GAMEPAD_IN);
  pdev->ep_in[EP_GAMEPAD_IN & 0xF].is_used = 0;
#endif
  USBD_LL_CloseEP(pdev, EP_SETUP_IN);
  pdev->ep_in[EP_SETUP_IN & 0xF].is_used = 0;
  USBD_LL_CloseEP(pdev, EP_SETUP_OUT);
  pdev->ep_out[EP_SETUP_OUT & 0xF].is_used = 0;
  return USBD_OK;
}

static uint8_t *report_desc_of(int interface, uint16_t *size) {
#ifndef USB_SETUP_ONLY
  if (interface == GAMEPAD_INTERFACE) {
    *size = sizeof(gamepad_report_desc);
    return gamepad_report_desc;
  }
#endif
  *size = sizeof(setup_report_desc);
  return setup_report_desc;
}

static uint8_t *hid_desc_of(int interface) {
#ifndef USB_SETUP_ONLY
  if (interface == GAMEPAD_INTERFACE) return config_desc + 9 + 9;
  return config_desc + 9 + 9 + 9 + 7 + 9;
#else
  return config_desc + 9 + 9;
#endif
}

static uint8_t class_setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req) {
  static uint8_t zeros[2] = {0, 0};
  int interface = LOBYTE(req->wIndex);

  if (interface < NUM_INTERFACES) {
    if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_CLASS) {
      switch (req->bRequest) {
        case HID_SET_IDLE :
          idle_state[interface] = HIBYTE(req->wValue);
          return USBD_OK;
        case HID_GET_IDLE :
          USBD_CtlSendData(pdev, &idle_state[interface], 1);
          return USBD_OK;
        case HID_SET_PROTOCOL :
          protocol[interface] = LOBYTE(req->wValue);
          return USBD_OK;
        case HID_GET_PROTOCOL :
          USBD_CtlSendData(pdev, &protocol[interface], 1);
          return USBD_OK;
      }
    } else if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_STANDARD) {
      switch (req->bRequest) {
        case USB_REQ_GET_STATUS :
          USBD_CtlSendData(pdev, zeros, 2);
          return USBD_OK;
        case USB_REQ_GET_INTERFACE :
          USBD_CtlSendData(pdev, zeros, 1);
          return USBD_OK;
        case USB_REQ_SET_INTERFACE :
          return USBD_OK;
        case USB_REQ_GET_DESCRIPTOR : {
          uint8_t *desc = NULL;
          uint16_t size = 0;
          if (HIBYTE(req->wValue) == HID_REPORT_DESC) {
            desc = report_desc_of(interface, &size);
          } else if (HIBYTE(req->wValue) == HID_DESCRIPTOR) {
            desc = hid_desc_of(interface);
            size = 9;
          }
          if (desc != NULL) {
            USBD_CtlSendData(pdev, desc, MIN(size, req->wLength));
            return USBD_OK;
          }
          break;
        }
      }
    }
  }
  USBD_CtlError(pdev, req);
  return USBD_FAIL;
}

static uint8_t class_data_in(USBD_HandleTypeDef *pdev, uint8_t epnum) {
  UNUSED(pdev);
#ifndef USB_SETUP_ONLY
  if (epnum == (EP_GAMEPAD_IN & 0xF)) {
    gamepad_busy = false;
    follow_pc();
  }
#endif
  if (epnum == (EP_SETUP_IN & 0xF)) setup_busy = false;
  return USBD_OK;
}

static uint8_t class_data_out(USBD_HandleTypeDef *pdev, uint8_t epnum) {
  UNUSED(pdev);
  // the endpoint stays closed until the main loop is done with the command
  if (epnum == EP_SETUP_OUT) command_ready = true;
  return USBD_OK;
}

static uint8_t *class_config_desc(uint16_t *length) {
  *length = sizeof(config_desc);
  return config_desc;
}

static uint8_t *class_qualifier_desc(uint16_t *length) {
  *length = 0; // only for high speed devices
  return NULL;
}

static USBD_ClassTypeDef usb_tracker_class = {
  .Init = class_init,
  .DeInit = class_deinit,
  .Setup = class_setup,
  .DataIn = class_data_in,
  .DataOut = class_data_out,
  .GetHSConfigDescriptor = class_config_desc,
  .GetFSConfigDescriptor = class_config_desc,
  .GetOtherSpeedConfigDescriptor = class_config_desc,
  .GetDeviceQualifierDescriptor = class_qualifier_desc,
};

// serial number: the chip's unique number and a letter for the kind of device
static uint8_t *serial_desc(USBD_SpeedTypeDef speed, uint16_t *length) {
  UNUSED(speed);
  __ALIGN_BEGIN static uint8_t desc[2 + 13*2] __ALIGN_END;
  const uint32_t *uid = (const uint32_t *)UID_BASE;
  uint32_t uid0 = uid[0] + uid[2], uid1 = uid[1];
  desc[0] = sizeof(desc);
  desc[1] = USB_DESC_TYPE_STRING;
  for (int i = 0; i < 12; i++) {
    int digit = (i < 8 ? uid0 >> (28 - 4*i) : uid1 >> (28 - 4*(i - 8))) & 0xF;
    desc[2 + 2*i] = digit < 10 ? '0' + digit : 'A' + digit - 10;
  }
  desc[2 + 2*12] = SERIAL_SUFFIX;
  *length = sizeof(desc);
  return desc;
}

void USB_Tracker_Init(void) {
  static USBD_DescriptorsTypeDef descriptors;
  descriptors = CUSTOM_HID_Desc;
  descriptors.GetSerialStrDescriptor = serial_desc;

  USBD_Init(&hUsbDeviceFS, &descriptors, DEVICE_FS);
  // the default places are for a single interface. The first 64 bytes are the table of the 8 endpoints
  PCD_HandleTypeDef *pcd = hUsbDeviceFS.pData;
  HAL_PCDEx_PMAConfig(pcd, 0x00, PCD_SNG_BUF, 0x40);
  HAL_PCDEx_PMAConfig(pcd, 0x80, PCD_SNG_BUF, 0x80);
  HAL_PCDEx_PMAConfig(pcd, EP_GAMEPAD_IN, PCD_SNG_BUF, 0xC0);
  HAL_PCDEx_PMAConfig(pcd, EP_SETUP_IN, PCD_SNG_BUF, 0x100);
  HAL_PCDEx_PMAConfig(pcd, EP_SETUP_OUT, PCD_SNG_BUF, 0x140);
  USBD_RegisterClass(&hUsbDeviceFS, &usb_tracker_class);
  USBD_Start(&hUsbDeviceFS);
}

void USB_Tracker_Disconnect(void) {
  USBD_Stop(&hUsbDeviceFS);
  HAL_PCD_DevDisconnect(hUsbDeviceFS.pData);
}

#ifndef USB_SETUP_ONLY
void USB_Tracker_SendGamepad(const void *report, uint8_t size) {
  if (hUsbDeviceFS.dev_state != USBD_STATE_CONFIGURED || gamepad_busy || size > sizeof(gamepad_report)) {
    set_timer_period(TIMER_PERIOD); // nobody collects the reports
    return;
  }
  gamepad_busy = true;
  memcpy(gamepad_report, report, size);
  report_time = TIM1->CNT;
  USBD_LL_Transmit(&hUsbDeviceFS, EP_GAMEPAD_IN, gamepad_report, size);
}
#endif

const Setup_Command_t *USB_Tracker_GetCommand(void) {
  return command_ready ? (const Setup_Command_t *)command : NULL;
}

void USB_Tracker_CommandDone(void) {
  command_ready = false;
  if (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED) {
    USBD_LL_PrepareReceive(&hUsbDeviceFS, EP_SETUP_OUT, command, SETUP_REPORT_SIZE);
  }
}

bool USB_Tracker_SendSetup(const void *report) {
  if (hUsbDeviceFS.dev_state != USBD_STATE_CONFIGURED || setup_busy) return false;
  setup_busy = true;
  memcpy(setup_report, report, SETUP_REPORT_SIZE);
  USBD_LL_Transmit(&hUsbDeviceFS, EP_SETUP_IN, setup_report, SETUP_REPORT_SIZE);
  return true;
}
