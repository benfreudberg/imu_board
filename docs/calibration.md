# Calibration

There is one calibration procedure, for the accelerometer and gyroscope. You only need to do it once. The magnetometer doesn't need to be calibrated, see [below](#what-the-device-learns-by-itself). Refer to the game-die-face description in the [mounting document](./mounting.md) for references below and for button labels.

## Calibrating the Gyroscope and Accelerometer

For all steps, it is important that the device is as still as possible. Exact orientation is less important.

1. Put the device flat on a table, press and hold B2 and then press B1. Then release both and keep the device perfectly still. The green LED flashes rapidly while the device waits a second and then measures for 2 seconds. If it moves in that time, it starts over by itself. When you see the green LED doing a short flash once per second, you have captured your gyroscope calibration data and the first of your `6` sets of accelerometer data.
1. Put the device in a new orientation such that a different face is pointing up. I do this by pressing the board against the side of a table. Press B1, release it and hold the device still until the rapid flashing stops. You'll now see a slightly longer flash on the green LED.
1. Repeat `step 2` 4 more times until you have done it once for all 6 faces pointing up. The order does not matter, but you must not repeat any faces. (For face 6, you can press it against the underside of a table.)
1. After the final face, the calculations for calibration will be performed and the new calibration values will be saved to non-volatile memory. They will be loaded each time the device is powered on.

If you do a bad job (too much motion, repeating a face, etc.), the device will reject the calibration and all the LEDs will start flashing. At this point, you must power cycle the device and try again. If you are in the middle of the process and know you've made a mistake, you can power cycle and start again. Accelerometer calibration values are not saved until you complete the whole process successfully. Gyroscope calibration values are saved immediately after `step 1` so you can calibrate just the gyroscope by doing `step 1` and then power cycling the device if you want.

## What the device learns by itself

* Every time it is powered on, the device measures the magnetometer's own offset. This takes less than 0.1 seconds and it doesn't matter how you hold it.
* While you use it, the device learns what is left of the gyroscope and magnetometer offsets, for example from metal parts on the board, magnets that move along with the device, or the gyroscope warming up. It needs some normal head movement for this, and the yaw can be off by a few degrees in the first minute.
* None of this is saved. It starts again each time the device is powered on.

Magnetic fields that *change* while you use the device, for example from a phone or a speaker that you put down next to it, are a different matter. The device ignores a reading that suddenly doesn't fit and relies on the gyroscope. If the field stays different for 10 seconds, the device accepts it as the new normal and keeps the yaw it had.

## Checking the result

Run OpenTrack while holding the device in your hands (rather than mounted to your head). Position it facing the screen and zero it with B0. Move it around for about a minute, then point it at the screen and zero it again. Then watch the raw yaw values as you quickly rotate the device 90 degrees around the vertical axis and then hold it still. The resulting output should be within a couple degrees of 90 (or -90) and should not drift more than a degree or two in either direction. Then rotate it back 180 degrees in the other direction quickly and look for the same things - the number it stops at (should be near -90 or 90) and how much drift there is while you're holding it still. Rotating it back to centered should give you a reading near 0, again, without significant drift.

If it does drift, try it further away from other objects first. Some objects you think are safe may not be, for example, one of my wooden desks causes inaccurate readings if I put the device too close. If that doesn't help, calibrate the gyroscope again (`step 1` above).
