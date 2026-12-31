/*
 * usb_tracker.h
 *
 * The USB side of the device, two HID interfaces:
 *   0: gamepad, for OpenTrack and games
 *   1: setup, for the setup program
 * The bootloader only has the setup interface (USB_SETUP_ONLY).
 */

#ifndef USB_TRACKER_H_
#define USB_TRACKER_H_

#include <stdbool.h>
#include "setup_protocol.h"

void USB_Tracker_Init(void);
// for the restart into another mode, so that the PC notices it
void USB_Tracker_Disconnect(void);

#ifndef USB_SETUP_ONLY
// skipped if the last report hasn't been picked up yet
void USB_Tracker_SendGamepad(const void *report, uint8_t size);
#endif

// Returns the next command from the PC or NULL. It stays valid until USB_Tracker_CommandDone() is called.
const Setup_Command_t *USB_Tracker_GetCommand(void);
void USB_Tracker_CommandDone(void);
// false if the last report hasn't been picked up yet
bool USB_Tracker_SendSetup(const void *report);

#endif /* USB_TRACKER_H_ */
