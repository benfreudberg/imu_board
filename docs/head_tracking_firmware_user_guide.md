# Head Tracking firmware user guide

* This head-tracker is designed to be used with the OpenTrack head tracking software available here: https://sourceforge.net/projects/opentrack.mirror/  
Please install this first.

* When you plug in the device, it will appear to your computer as a USB gamepad. You can test its function by opening the `Set up usb game controllers` tool in windows. You should see an active signal on the X, Y, and Z rotation signals as you rotate the device.

* Open the [setup program](#the-setup-program) and do these two things. You only have to do them once.
  * <font size="5"> [calibration](./calibration.md)
  * [mounting](./mounting.md) </font>

* Copy [imu_headtracker.ini](../other/imu_headtracker.ini) into `/Documents/opentrack-2.3`.

* Launch OpenTrack and select `imu_headtracker.ini` as your profile. `Input` should say `Joystick input`. Click the hammer and select the correct device. Make sure that yaw, pitch, and roll have axis 7, 5, and 6 selected respectively.  Click `Start` and you should see the little octopus guy moving around as you rotate the device.

* When you're ready to go, sit with your head in a neutral position and press OpenTrack's `Center` key. In the profile above it's `+` on the number pad, you can change it in OpenTrack's options. You have to do this each time you've plugged in the device.

* Right after you plug in the device, the yaw can drift by a few degrees while the device [learns its sensor offsets](./calibration.md#what-the-device-learns-by-itself). Move your head normally for about a minute and then center again if it is off.

* If the device had an older firmware version before, select it again in the settings of OpenTrack's joystick input. For Windows it's a different device now.

## The setup program

[tracker_setup.exe](../latest_binaries/tracker_setup.exe) is for Windows and doesn't have to be installed. Windows will probably warn you the first time you start it, because the program isn't signed. Click `More info` and `Run anyway`. You can use it while OpenTrack is running.

<img src="./imgs/setup_home.png" alt="setup program" width="700"/>

* The picture shows your head as the device sees it, from behind.
* `Center` does the same as the center key of OpenTrack, but on the device itself. It also corrects the tilt if the device sits a little crooked today. It is forgotten when you unplug the device.
* `Update` installs [new firmware](./flashing.md).
* `More` shows the saved settings, and you can reset them there.
