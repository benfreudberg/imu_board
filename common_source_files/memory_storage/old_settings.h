/*
 * old_settings.h
 *
 * Before version 2.1.0, the settings were in a separate memory chip (FM25L16B) on the sensors' SPI bus. They are copied
 * to the flash memory the first time this firmware runs, so that nobody has to calibrate again after the update. Boards
 * without the chip work the same, there's just nothing to copy.
 *
 * On boards that have the chip, its CS pin has to stay high (gpio.c), otherwise it disturbs the sensors.
 */

#ifndef OLD_SETTINGS_H_
#define OLD_SETTINGS_H_

#include "calibration.h"

// false: there's no chip or nothing in it. The values aren't checked
bool OLD_ReadSettings(CAL_Data_t *data);

#endif /* OLD_SETTINGS_H_ */
