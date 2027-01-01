# Updating the firmware

Open the [setup program](./head_tracking_firmware_user_guide.md#the-setup-program), click `Update` and then `Install the latest version`. It takes a few seconds and keeps your calibration and mounting. If the device had a version before 2.1.0, you have to do both again after the update. If you've built your own binary, use `Install a file from this PC` instead.

If the update is interrupted, nothing is broken. The device waits for new firmware the next time you plug it in, and you can simply do the update again.

# Flashing for the first time

The setup program needs firmware version 2.0.0 or newer on the device. A new device, or one with older firmware, has to be flashed in a different way once. The same works if the device doesn't start at all any more.

If you have a ST-link V2 programmer like [this one](https://www.amazon.com/HiLetgo-Emulator-Downloader-Programmer-STM32F103C8T6/dp/B07SQV6VLZ/ref=sr_1_4?dchild=1&keywords=stlink+v2&qid=1607575790&sr=8-4), you can use it along with either of these pieces of free software:
* [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html)
* [STM32CubeIDE](https://www.st.com/en/development-tools/stm32cubeide.html) (also good for editing, building, and debugging code)

If you don't have one, you can load the binary via USB with the STM32CubeProgrammer software. I'm only going to discuss this method because I assume that if you've got an ST-link V2 programmer, you already know how to use it or can find out elsewhere.

1. While the device is *unplugged*, press and hold B0 (refer to the [mounting document](./mounting.md) for button labels).
1. While holding B0, plug in the device, then release B0. No LEDs will come on, that's OK.
1. Open the STM32CubeProgrammer software (it's OK if it was already open).
1. Click the `refresh button` under `USB configuration` -- `Port` should be populated with `USB1`.
1. Click `Connect`.
1. Click `Open File` and then select the `.bin` binary file you want to load.
1. Click `Download`.
1. When it's done, click `Disconnect`.
1. Unplug the device, and then press B0 *while it is unplugged*.
1. Plug it back in and it will be running the new firmware.

If the setup program can talk to the device, you don't need the button. Click `More` and then `Start DFU mode`, continue with step 3, and unplug the device when you're done.

The default firmware binary can be found [here](./../latest_binaries/headtracker_firmware.bin). It contains the bootloader and the firmware, and its start address is `0x08000000`.

<img src="./imgs/programmer_screenshot1.jpg" alt="programmer1" width="1000"/>
<br/><br/>
<img src="./imgs/programmer_screenshot2.jpg" alt="programmer2" width="1000"/>

# Building it yourself

There are two STM32CubeIDE projects:
* `bootloader` is what makes updates with the setup program possible. It is in the first 16 kB of the flash memory and never changes during an update. Building it (`Release`) updates [bootloader.bin](./../bootloader/bootloader.bin).
* `headtracker_firmware` is the firmware itself. It starts at `0x08004000` and includes `bootloader.bin`, so you only have to build this one if you didn't change the bootloader. The result works with the setup program, STM32CubeProgrammer and the debugger.

The last 4 kB of the flash memory, from `0x0801F000`, are for the calibration and the mounting ([flash_store.c](./../common_source_files/memory_storage/flash_store.c)). An update doesn't change them, but `Full chip erase` in STM32CubeProgrammer deletes them.

Change the version number in [app_info.c](./../headtracker_firmware/Core/Src/app_info.c) for each release.

The `mag_data_logging` project doesn't have a bootloader and overwrites it. After using it, you have to flash the normal binary with STM32CubeProgrammer again.

The [setup program](./../setup_program) is built with [build.cmd](./../setup_program/build.cmd). It uses the C# compiler that is part of Windows, so you don't have to install anything. [This document](./setup_protocol.md) describes how it talks to the device.
