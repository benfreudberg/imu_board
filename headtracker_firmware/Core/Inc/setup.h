/*
 * setup.h
 *
 * Answers the setup program on the PC, see setup_protocol.h
 */

#ifndef SETUP_H_
#define SETUP_H_

#include <stdint.h>

// called with every new imu reading (1 kHz) after the gamepad report has been sent
void SETUP_Process(const int16_t IMU_raw[7]);

#endif /* SETUP_H_ */
