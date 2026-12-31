# Calibration

You only need to calibrate the device once. It's done with the [setup program](./head_tracking_firmware_user_guide.md#the-setup-program): click `Start` next to `Calibrate the sensors` and follow the instructions. It takes about a minute.

<img src="./imgs/setup_calibration.png" alt="calibration" width="700"/>

* Lay the device flat on the table first, with the components up and the cable to the left. From this the program knows where you are, so that its picture of the device matches what you see.
* Then you hold it in five more positions, so that each of its sides points up once: face down, and then with the cable up, left, down and right while the components face you. The solid picture shows how you hold it now, the blue one shows how you should hold it.
* The first position is also used for the gyroscope, so hold the device against a table in order to make sure it is perfectly still. In the other positions you can hold it in your hand.
* The orientation only has to be roughly right. The picture turns green when it is, and the program continues by itself when the device was still for long enough.
* The result is saved on the device when all six sides are done. If something went wrong or if you cancel, the old calibration is kept.

The magnetometer doesn't need to be calibrated.

## What the device learns by itself

* Every time it is powered on, the device measures the magnetometer's own offset. This takes less than 0.1 seconds and it doesn't matter how you hold it.
* 5 seconds after it is powered on, it learns the magnetic field again, because it was probably plugged in close to the PC and then moved to its usual place.
* While you use it, the device learns what is left of the gyroscope and magnetometer offsets, for example from metal parts on the board, magnets that move along with the device, or the gyroscope warming up. It needs some normal head movement for this, and the yaw can be off by a few degrees in the first minute.
* None of this is saved. It starts again each time the device is powered on.

Magnetic fields that *change* while you use the device, for example from a phone or a speaker that you put down next to it, are a different matter. The device ignores a reading that suddenly doesn't fit and relies on the gyroscope. If the field stays different for 10 seconds, the device accepts it as the new normal and keeps the yaw it had.

## Checking the result

Open the setup program and hold the device in your hands (rather than mounted to your head). Position it facing the screen and click `Center`. Move it around for about a minute, then point it at the screen and click `Center` again. Then watch the yaw value as you quickly rotate the device 90 degrees around the vertical axis and then hold it still. The result should be within a couple degrees of 90 (or -90) and should not drift more than a degree or two in either direction. Then rotate it back 180 degrees in the other direction quickly and look for the same things - the number it stops at (should be near -90 or 90) and how much drift there is while you're holding it still. Rotating it back to centered should give you a reading near 0, again, without significant drift.

If it does drift, try it further away from other objects first. Some objects you think are safe may not be, for example, one of my wooden desks causes inaccurate readings if I put the device too close. If that doesn't help, repeat the calibration.
