/*
 * app_info.c
 *
 * Version of the firmware. The linker script puts it behind the interrupt vectors.
 * The finished bootloader is included too, so there is a single file to load onto a new device.
 */

#include "setup_protocol.h"

const App_Info_t APP_INFO __attribute__((section(".app_info"), used)) = {
  .magic = APP_INFO_MAGIC,
  .version = {2, 2, 0},
  .protocol = SETUP_PROTOCOL_VERSION,
};

// The path starts in the Debug or Release folder. Clean the project after building a new bootloader.
__asm__(
  ".section .bootloader, \"a\"\n"
  ".incbin \"../../bootloader/bootloader.bin\"\n"
  ".previous\n");
