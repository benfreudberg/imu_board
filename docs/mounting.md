# Mounting

Imagine the device is a cube - we will label each face like the faces of a standard game die. <img src="./imgs/game_die.jpg" alt="die" width="50"/>

| Face description | Face number |
| ---------------- | ----------- |
| Top Face with all components | Face 1 |
| Face opposite usb port | Face 2 |
| Face with buttons | Face 3 |
| Face opposite buttons | Face 4 |
| Face with usb port | Face 5 |
| Bottom face with github url | Face 6 |

<img src="./imgs/board_diagram.jpg" alt="mounted" width="1000"/>
<br/><br/>

You can mount the tracker to headphones or a hat or anything else that is firmly attached to your head. Some things to consider:
* Any position works, you tell the device about it [afterwards](#telling-the-device-how-it-is-mounted). It doesn't have to be straight, and no face has to point in a certain direction.
* The magnetometer is sensitive to any magnets, ferromagnetic materials, and wires with significant current flowing through them. Try to find a spot to mount it away from any of these things. The device can learn the influence of a magnet that always stays in the same place relative to it, but it works better without one. Keep in mind, the speakers in your headphones have magnets in them. You can test a prospective location by looking at the live picture in the setup program while you're holding the device still and then bring your headphones/hat/ect. close to the device in the place you intend to mount it. If the picture shows phantom rotation, then that is not a good spot to mount it.
* Use an extra flexible USB cable if you have one.
* Mount it as securely as possible, you don't want it being moved around by the cable in when you turn your head. I used hot glue and zip ties.

<img src="./imgs/mounted.jpg" alt="mounted" width="1000"/>

## Telling the device how it is mounted

Put on your headgear with the device, open the [setup program](./head_tracking_firmware_user_guide.md#the-setup-program) and click `Start` next to `Set up the mounting`. It will ask you to look straight ahead for a second, to nod three times, and then to tilt your head to the left and to the right, two times each. Gravity shows the device what is up. Nodding and tilting both show what is forwards, so the program can compare them, and asks you to try again if they don't fit together. The result is most accurate if you nod straight down and tilt straight to the side. It doesn't matter if your head turns a bit while you do it.

After that you can see a head that moves like yours, so you can check the result before you save it.

You only have to do this again if you attach the device in a different way. If it sits a little differently each time you put it on, that's what centering is for.

Until you've done this, the device assumes that face 1 is up and face 3 is forwards.
