# Head Tracking firmware user guide

* This head-tracker is designed to be used with the OpenTrack head tracking software available here: https://sourceforge.net/projects/opentrack.mirror/  
Please install this first.

* When you plug in the device, it will appear to your computer as a USB gamepad. You can test its function by opening the `Set up usb game controllers` tool in windows. You should see an active signal on the X, Y, and Z rotation signals as you rotate the device.

* Open the [setup program](#the-setup-program) and do these two things. You only have to do them once.
  * <font size="5"> [calibration](./calibration.md)
  * [mounting](./mounting.md) </font>

* Copy [imu_headtracker.ini](../other/imu_headtracker.ini) into `/Documents/opentrack-2.3`.

* Launch OpenTrack and select `imu_headtracker.ini` as your profile. `Input` should say `Joystick input`. Click the hammer and select the correct device. Make sure that yaw, pitch, and roll have axis 7, 5, and 6 selected respectively.  Click `Start` and you should see the little octopus guy moving around as you rotate the device.

* On Windows 11, OpenTrack 2026.1.0 and older slows down from 250 to about 65 updates per second when its window is minimized or completely covered, for example by a game in full screen. That adds a few milliseconds of lag and makes the view less smooth. It's [fixed](https://github.com/opentrack/opentrack/pull/2283) in versions released after that. Until you have one, keep at least a part of the OpenTrack window visible while you play, for example on a second monitor.

* Each time you want to play:
  1. Put on your headgear with the device, sit with your head in a neutral position and look straight ahead.
  1. Open the setup program, click `Center` and close the program again. The device remembers the center until you unplug it.
  1. Start OpenTrack and then the game.

* Right after you plug in the device, the yaw can drift by a few degrees while the device [learns its sensor offsets](./calibration.md#what-the-device-learns-by-itself). If you've just plugged it in, move your head normally for about a minute before you center it.

* If the device had an older firmware version before, select it again in the settings of OpenTrack's joystick input. For Windows it's a different device now.

## The setup program

[tracker_setup.exe](../latest_binaries/tracker_setup.exe) is for Windows and doesn't have to be installed. Windows will probably warn you the first time you start it, because the program isn't signed. Click `More info` and `Run anyway`. You can use it while OpenTrack is running.

<img src="./imgs/setup_home.png" alt="setup program" width="700"/>

* The picture shows your head as the device sees it, like in a mirror.
* `Center` makes the direction you're looking in the new straight ahead. It also corrects the tilt if the device sits a little crooked today. The device remembers it until you unplug it.
* You don't need the center function of OpenTrack. If you've used it anyway, its center comes on top of the one on the device, so center in the setup program first and then in OpenTrack.
* `Update` installs [new firmware](./flashing.md).
* `More` shows the saved settings, and you can reset them there.
