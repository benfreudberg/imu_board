# How the setup program talks to the device

The device is a composite USB device with two HID interfaces. Windows has drivers for both.

| Interface | Usage page / usage | Endpoints | Purpose |
| --------- | ------------------ | --------- | ------- |
| 0 | 1 / 5 (gamepad) | IN 0x81 | 6 axes with 16 bits, 1000 reports per second. The first three are always in the center, then pitch, roll and yaw |
| 1 | 0xFF00 / 1 | IN 0x82, OUT 0x03 | setup, described here |

The device adjusts its timer to the PC, so that each gamepad report is ready about 0.1 ms before the PC collects it. Without that, the two clocks drift against each other, and the reports are up to 1 ms old or get skipped.

The [bootloader](./../bootloader) only has the setup interface. The serial number ends with `T` for the firmware and with `B` for the bootloader, so that Windows doesn't mix them up.

All setup reports have 64 bytes and no report ID. Numbers are little endian. The exact layout is in [setup_protocol.h](./../headtracker_firmware/USB_Device/App/setup_protocol.h).

## Commands

The PC sends the number of the command, any number to recognize the reply, and up to 62 bytes of data. The device answers each command with one reply: `2`, the command, the same number, the result (0: OK, 1: unknown command, 2: wrong data, 3: it didn't work, for example because the settings couldn't be saved) and up to 60 bytes of data. Wait for the reply before sending the next command.

| Command | Data | What it does |
| ------- | ---- | ------------ |
| 0x01 | | Reply: protocol version, firmware or bootloader, firmware version, whether it is calibrated and the mounting is set, start and size of the firmware's memory |
| 0x02 | | Sends 50 status reports per second for 3 seconds. Repeat it to get more |
| 0x03 | | Reply: the saved settings |
| 0x04 | accelerometer offset and scale, gyroscope offset | Saves the calibration. Implausible values are refused |
| 0x05 | quaternion from the board's axes to the head's axes, yaw that is straight ahead | Saves the mounting. The yaw isn't saved |
| 0x06 | | Centers yaw, pitch and roll. Not saved |
| 0x07 | | Resets all settings |
| 0x10 | | Restarts and stays in the bootloader |
| 0x11 | | Restarts in the DFU mode of the chip |

A status report starts with `1` and has the attitude of the board and of the head, and the average and the range of the raw accelerometer and gyroscope readings since the last report.

## Update

These commands only work in the bootloader.

| Command | Data | What it does |
| ------- | ---- | ------------ |
| 0x20 | size, CRC-32 | Erases the old firmware |
| 0x21 | position, size, up to 56 bytes | Writes the next part |
| 0x22 | | Checks the CRC and makes the firmware valid |
| 0x23 | | Restarts |

The bootloader starts the firmware if its beginning is valid. That part is erased first and written last, after everything else was checked, so incomplete firmware is never started. If the firmware crashes within 10 seconds 3 times in a row, the bootloader doesn't start it any more and waits for an update.
