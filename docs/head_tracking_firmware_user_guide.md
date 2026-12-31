# Head Tracking firmware user guide

* This head-tracker is designed to be used with the OpenTrack head tracking software available here: https://sourceforge.net/projects/opentrack.mirror/  
Please install this first.

* When you plug in the device, it will appear to your computer as a USB gamepad. You can test its function by opening the `Set up usb game controllers` tool in windows. You should see an active signal on the X, Y, and Z rotation signals as you rotate the device.

* Copy [imu_headtracker.ini](../other/imu_headtracker.ini) into `/Documents/opentrack-2.3`.

* Launch OpenTrack and select `imu_headtracker.ini` as your profile. `Input` should say `Joystick input`. Click the hammer and select the correct device. Make sure that yaw, pitch, and roll have axis 7, 5, and 6 selected respectively.  Click `Start` and you should see the little octopus guy moving around as you rotate the device.

* There are a lot of settings you can play around with, but first you should take care of
  * <font size="5"> [calibration](./calibration.md)
  * [mounting](./mounting.md) </font>


* After you've mounted it and are ready to go, sit with your head in a neutral position and press B0 (refer to the [mounting document](./mounting.md) for button labels) - this will set your yaw zero point. Do this at the place where you use the device, because it also remembers the magnetic field there. It is probably best not to use the OpenTrack zeroing function, but you can try it if you want.

* Right after you plug in the device, the yaw can drift by a few degrees while the device [learns its sensor offsets](./calibration.md#what-the-device-learns-by-itself). Move your head normally for about a minute and then press B0 again if the center is off.

* If you power up the device near a source of magnetic interference, bring it to its usual place and press B0. The [calibration doc](./calibration.md#checking-the-result) describes a quick test you can run to see if everything works as it should.
