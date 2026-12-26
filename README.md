# Wi-Fi CSI Perimeter Radar

![The remote showing HUMAN DETECTED, with two sensor nodes](media/photos/hero.jpg)

**An invisible tripwire made from low-cost ESP32 boards.** Two small nodes send Wi-Fi frames to a remote. When a person moves near the beams, the signal changes and the remote shows an alert. It uses no camera, no wearable and no internet connection.

![Live test with the room lights off](media/video/live-test-dark.gif)

*Live test at real speed, with the room lights off.*

**Watch:** [full project film](https://dhanujelam.github.io/wifi-csi-perimeter-radar/media/video/project-film.mp4) · [test in the dark](https://dhanujelam.github.io/wifi-csi-perimeter-radar/media/video/live-test-dark.mp4) · [test with lights on](https://dhanujelam.github.io/wifi-csi-perimeter-radar/media/video/live-test-light.mp4) · [how it works](https://dhanujelam.github.io/wifi-csi-perimeter-radar/media/video/how-it-works.mp4)

**Read:** [the full report](docs/REPORT.md), with components, wiring, signal processing, results and limits

## How it works

![Animation of a person crossing the Wi-Fi beams](media/video/how-it-works.gif)

1. **Send.** Each node sends 21 to 25 Wi-Fi frames a second.
2. **Measure.** The remote reads the strength of 52 separate tones in every frame.
3. **Learn.** With the room still, it stores the normal pattern and its noise.
4. **Compare.** A moving body changes the pattern.
5. **Alert.** If the change stays above the limit, the screen shows HUMAN DETECTED. It clears itself when the movement stops.

## What it is made of

![Labelled front of the remote](media/photos/remote-front-labelled.jpg)

| Unit | Main parts |
| :--- | :--- |
| Remote | ESP32 DevKit, 1.8 inch ST7735 TFT, HW-478 RGB LED, two push buttons, two 18650 cells, buck converter, slide switch |
| Each node | ESP32 board, TP4056 USB-C charger, LiPo pouch cell, rocker switch, header sockets |

![Labelled views of the sensor nodes](media/photos/nodes-top-labelled.jpg)

[See inside the remote, the node stack and the wiring](docs/REPORT.md#3-components).

## Prototype status

| Works now | Still in progress |
| :--- | :--- |
| Detects hand and body movement with two beams | Small movements, such as a cough, can set it off |
| Clears itself when movement stops | Node signal is weaker than the target |
| Runs fully offline on one ESP32 | The 20-pass reliability test has not been run |
| Works with the lights off | The elephant class is experimental and unproven |

![Recorded scores for an empty table and for hand passes](media/diagrams/recorded-response.png)

## Quick start

1. Install the ESP32 board package 3.x, Adafruit GFX, and Adafruit ST7735 and ST7789 in the Arduino IDE.
2. Set your boards' addresses in `firmware/RX_firmware/config.h` and `firmware/TX_firmware/TX_firmware.ino`.
3. Flash the remote, then each node with its own `TX_ID`.
4. Place the nodes 1.5 to 2 m from the remote and switch everything on.
5. Stay still until the screen says **Clear**, then move a hand through one beam.

The [build section](docs/REPORT.md#11-build-it-and-run-it) has the full steps. Read the [battery safety notes](docs/REPORT.md#12-battery-safety) before powering it from cells.

## Repository layout

```text
docs/REPORT.md            Full project report
firmware/RX_firmware/     Remote: capture, detection, screen and light
firmware/TX_firmware/     Sensor node transmitter
firmware/laptop_alert/    Optional USB event listener
media/photos/             Product photos, plain and labelled
media/diagrams/           Wiring, screens and results
media/video/              Project film, live tests and animation
```

The photos and videos were edited for clarity. The report explains [exactly what was changed](docs/REPORT.md#14-how-the-photos-and-videos-were-edited).

## Licence

Released under the [MIT License](LICENSE).
