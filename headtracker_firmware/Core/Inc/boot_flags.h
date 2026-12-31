/*
 * boot_flags.h
 *
 * Messages between the firmware and the bootloader. They are kept in backup registers, which survive a restart but not
 * a power loss. Used by both projects.
 */

#ifndef BOOT_FLAGS_H_
#define BOOT_FLAGS_H_

#include "stm32g4xx.h"

#define BOOT_REQUEST_NONE     0
#define BOOT_REQUEST_UPDATE   0x55504454U // stay in the bootloader and wait for new firmware
#define BOOT_REQUEST_DFU      0x44465521U // start the DFU mode in the chip's ROM

static inline void BOOT_EnableFlags(void) {
  RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN | RCC_APB1ENR1_RTCAPBEN;
  (void)RCC->APB1ENR1;
  PWR->CR1 |= PWR_CR1_DBP;
  while (!(PWR->CR1 & PWR_CR1_DBP));
}

#define BOOT_REQUEST          (TAMP->BKP0R)
// how often in a row the watchdog had to restart the firmware
#define BOOT_FAILED_STARTS    (TAMP->BKP1R)

// the bootloader starts the watchdog, the firmware has to do this at least every 4 seconds
static inline void BOOT_FeedWatchdog(void) {
  IWDG->KR = 0xAAAA;
}

#endif /* BOOT_FLAGS_H_ */
