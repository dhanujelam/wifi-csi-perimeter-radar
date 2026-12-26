# Wi-Fi CSI Perimeter Radar: project report

A tabletop prototype that detects people from changes in Wi-Fi signals. It uses no camera, no wearable and no internet connection.

**Prototype status, 26 December 2026.** Two nodes and one remote detect hand and body movement and clear themselves afterwards. The system is still too sensitive to small movements, and the formal reliability test has not been run. [Section 9](#9-tests-and-results) has the measurements and [section 10](#10-known-problems) lists the known problems.

## Contents

1. [The idea](#1-the-idea)
2. [System overview](#2-system-overview)
3. [Components](#3-components)
4. [Wiring](#4-wiring)
5. [How Wi-Fi can sense a person](#5-how-wi-fi-can-sense-a-person)
6. [Signal processing, step by step](#6-signal-processing-step-by-step)
7. [How the remote decides](#7-how-the-remote-decides)
8. [Screens, light and buttons](#8-screens-light-and-buttons)
9. [Tests and results](#9-tests-and-results)
10. [Known problems](#10-known-problems)
11. [Build it and run it](#11-build-it-and-run-it)
12. [Battery safety](#12-battery-safety)
13. [Next steps](#13-next-steps)
14. [How the photos and videos were edited](#14-how-the-photos-and-videos-were-edited)

---

## 1. The idea

Farms near forests need to know when a person or an animal crosses their boundary at night. Cameras need light and raise privacy concerns. Passive infrared sensors react to heat and sunlight.

Wi-Fi signals already fill the space between two radios. A body in that space reflects, blocks and bends the signal. An ESP32 can measure this change in detail, so a pair of low-cost boards can act as an invisible tripwire.

This prototype proves the idea on a table: a hand or body moving near the beams changes the remote's screen.

## 2. System overview

![The remote and two sensor nodes](../media/photos/hero.jpg)

| Unit | Quantity | Job |
| :--- | :---: | :--- |
| Sensor node | 2 in use, 1 spare | Sends short Wi-Fi frames at a fixed rate |
| Remote | 1 | Receives the frames, measures the channel, decides and shows the result |
| Laptop listener | Optional | Logs events over USB and plays a siren for the elephant class |

```mermaid
flowchart LR
    N1["Node 1<br/>ESP32 transmitter"] -- "Wi-Fi beam" --> A["Space being watched"]
    N2["Node 2<br/>ESP32 transmitter"] -- "Wi-Fi beam" --> A
    A --> R["Remote<br/>ESP32 receiver"]
    R --> S["TFT screen"]
    R --> L["Status light"]
    R -. "USB serial" .-> P["Laptop listener"]
```

The radios talk directly to each other with ESP-NOW on Wi-Fi channel 1. There is no router, SIM card or cloud service.

The remote accepts three nodes and uses the first two that are ready when it calibrates. If one of those is off, the spare takes its place at the next calibration.

## 3. Components

### The remote

![Labelled front of the remote](../media/photos/remote-front-labelled.jpg)

| Part | Details | What it does here |
| :--- | :--- | :--- |
| ESP32 DevKit | 30-pin board, USB-C | Captures the Wi-Fi measurements and runs all the detection |
| Colour TFT | 1.8 inch, ST7735 driver, 160 × 128 | Shows the beams, signal strength and alerts |
| RGB LED module | HW-478 | Status light. The red channel is dead and is not driven |
| Black button | Push button | Tap to change page, hold for 1 second to change sensitivity |
| Red button | Push button | Tap to silence an alert, hold for 1 second to calibrate again |

![Labelled inside of the remote](../media/photos/remote-inside-labelled.jpg)

| Part | Details | What it does here |
| :--- | :--- | :--- |
| Two 18650 cells | Li-ion, in a two-cell holder | Power the remote away from a USB port |
| Buck converter | Module with an adjustment screw | Steps the battery voltage down |
| Slide switch | Mounted in the side wall | Turns battery power on and off |
| Perfboard | Hand soldered | Carries every part on the front panel |
| Card box | Hinged, covered in black | Holds the electronics and opens for battery access |

### The sensor nodes

![Labelled top and bottom views of the nodes](../media/photos/nodes-top-labelled.jpg)

![Labelled side view of a node](../media/photos/nodes-side-labelled.jpg)

| Part | Details | What it does here |
| :--- | :--- | :--- |
| ESP32 board | Two board styles are used, both USB-C | Sends the sensing frames |
| TP4056 module | Marked HW-373, USB-C | Charges the cell and protects it |
| LiPo pouch cell | Single cell | Powers the node |
| Rocker switch | Panel type | Turns the node on and off |
| Header sockets | Soldered to the perfboard | Let the ESP32 unplug for repair or flashing |
| Perfboard | Hand cut and soldered | Joins the charger, battery and ESP32 |

## 4. Wiring

![Remote wiring diagram](../media/diagrams/wiring-remote.png)

| Signal | GPIO | Notes |
| :--- | :---: | :--- |
| TFT chip select | 5 | |
| TFT data or command | 27 | |
| TFT reset | 4 | |
| TFT clock | 18 | Hardware SPI at 16 MHz |
| TFT data | 23 | Hardware SPI |
| LED green | 21 | PWM, 5 kHz. See [known problems](#10-known-problems) |
| LED blue | 19 | PWM, 5 kHz. See [known problems](#10-known-problems) |
| LED red | 33 | Left as an input because the channel is dead |
| Black button | 25 | Internal pull-up, pressed is low |
| Red button | 26 | Internal pull-up, pressed is low |

These numbers come from [`config.h`](../firmware/RX_firmware/config.h). The firmware does not record the supply and backlight wiring, so check those against the markings on your own modules.

![Node power path](../media/diagrams/wiring-node.png)

The node firmware uses no external pins. Each node only needs power.

## 5. How Wi-Fi can sense a person

A Wi-Fi frame is not one single tone. In the 802.11g mode used here it is spread across 52 narrow tones called **subcarriers**.

Each tone reaches the remote along many paths at once: straight across, off the table, off the walls. The paths add up differently for each tone, so some arrive strong and some arrive weak. The resulting shape works like a fingerprint of the room.

When a body moves into the space, it blocks some paths and creates new ones. The fingerprint changes shape. **Channel State Information**, or CSI, is the ESP32's measurement of that fingerprint for every frame.

![Illustration of a person crossing one beam](../media/diagrams/how-it-works.png)

*Illustration. The bars and the meter are drawn to explain the idea and are not recorded data. [Watch the animated version](https://dhanujelam.github.io/wifi-csi-perimeter-radar/media/video/how-it-works.mp4).*

Ordinary signal strength gives one number per frame. CSI gives 52, so it can show a change even when the total strength stays the same.

## 6. Signal processing, step by step

```mermaid
flowchart TD
    A["Frame arrives<br/>128 bytes of CSI"] --> B["Get the strength of 52 tones"]
    B --> C["Scale the tones to remove overall loudness"]
    C --> D["Drop short glitches"]
    D --> E["Smooth: fast copy and slow copy"]
    E --> F["Shape change<br/>fast copy against learned room"]
    E --> G["Motion<br/>fast copy against slow copy"]
    A --> H["Signal strength change in dB"]
    F --> I["Presence score"]
    H --> I
    G --> J["Motion score"]
    I --> K["Beam disturbed or not"]
    J --> K
```

The code is in [`dsp.cpp`](../firmware/RX_firmware/dsp.cpp). Every beam goes through the same steps on its own.

1. **Send.** Nodes 1, 2 and 3 send every 40, 43 and 47 ms. The different periods stop them colliding on every frame. All frames use 802.11g at 24 Mbps, because that mode always carries the 52-tone measurement.
2. **Capture.** The remote checks the sender's address, then puts the 128-byte measurement into a 16-slot queue for that node.
3. **Get the tone strengths.** Each tone arrives as two numbers, and its strength is `sqrt(im² + re²)`. Unused tones are skipped.
4. **Scale.** All 52 values are divided by their combined size. This removes changes in overall loudness and keeps only the shape.
5. **Drop glitches.** A frame that suddenly looks very different is ignored, for up to two frames in a row. A real change lasts longer than that.
6. **Smooth.** The remote keeps a fast average and a slow average of the shape.
7. **Compare.** Three values come out:
   - **Shape change:** how far the fast average is from the learned room.
   - **Motion:** how far the fast average is from the slow average.
   - **Level change:** how many dB the signal strength has moved from the learned value.
8. **Score.** Each value is compared with the noise measured during calibration:

```text
limit    = max(4 × standard deviation, 1.25 × (peak − mean), minimum floor)
score    = (value − mean) / (limit × sensitivity)
presence = sqrt(shape score² + level score²)
```

A presence score of 1 is the alert limit. The sensitivity value is 6.5 for LOW, 4.5 for NORMAL and 3.0 for HIGH, so a higher value needs a bigger change.

9. **Adapt slowly.** While the room is clear, the learned pattern follows slow drift. If an object is left in place and stays still for 30 seconds, it becomes part of the learned room.

## 7. How the remote decides

The logic is in [`detector.cpp`](../firmware/RX_firmware/detector.cpp) and runs 20 times a second.

```mermaid
stateDiagram-v2
    [*] --> Finding
    Finding --> StepBack: two nodes ready for 1 s
    StepBack --> Learning: 3 s countdown
    Learning --> StepBack: movement seen
    Learning --> Clear: 8 s learned
    Clear --> Human: a beam is disturbed
    Human --> Clear: beams are quiet
    Human --> Elephant: both beams strongly blocked
    Elephant --> Clear: beams are quiet
    Clear --> NoSignal: both nodes lost
    Human --> NoSignal: both nodes lost
    NoSignal --> Clear: a node returns
```

| Rule | Setting |
| :--- | :--- |
| Beam becomes disturbed | Score at or above 1 for 2 frames in a row |
| Weaker trigger | Score at or above 0.75 when motion is also above its limit |
| Beam recovers | Score below 0.70 for 8 frames in a row |
| Shortest alert | 1 second |
| Alert ends | 0.7 seconds after the last disturbed beam |
| Node counted as lost | No frame for 1 second |
| Calibration | 3 seconds for the pattern, then 5 seconds for the noise |
| Movement during calibration | Tries again up to 10 times, then continues and shows "Noisy room" |

**HUMAN means "something is moving in the beams".** The remote cannot tell a person from another moving object of similar size.

**ELEPHANT is experimental.** The rule needs both beams strongly disturbed and an average signal drop of at least 9 dB. It has never been tested on an elephant or on a realistic model.

## 8. Screens, light and buttons

![All screens drawn by the firmware](../media/diagrams/screens.png)

*Every screen, produced by running the project's display code on a computer. The values are samples.*

| Screen | Meaning |
| :--- | :--- |
| Finding nodes | Waiting for two nodes. Shows signal strength and frames per second |
| Step back | Countdown before calibration |
| Learning | Recording the empty room |
| Live beams | Normal view. A beam ripples and turns amber when disturbed |
| HUMAN DETECTED | A beam is disturbed |
| ELEPHANT DETECTED | Experimental large-object alert |
| Signal | The 52 tones now, the learned pattern as white marks, and recent scores |

| Button | Tap | Hold for 1 second |
| :--- | :--- | :--- |
| Black | Switch between Live beams and Signal | Change sensitivity |
| Red | Silence the current alert | Calibrate again |

**Laptop listener.** The remote prints a status line 10 times a second at 115200 baud. The scripts in [`laptop_alert`](../firmware/laptop_alert) print each change of state and play a siren for the elephant class only.

## 9. Tests and results

### Filmed test

| Clip | What it shows |
| :--- | :--- |
| [Lights off, 9.8 s](https://dhanujelam.github.io/wifi-csi-perimeter-radar/media/video/live-test-dark.mp4) | Two detections, and the screen clears after each one |
| [Lights on, 11 s](https://dhanujelam.github.io/wifi-csi-perimeter-radar/media/video/live-test-light.mp4) | The alert stays on for most of the clip while a hand and the person filming are close by |

The timeline in each video follows the remote's own screen, frame by frame.

### Recorded bench data

![Disturbance score for an empty table and for hand passes](../media/diagrams/recorded-response.png)

| Measurement | Result |
| :--- | :--- |
| Highest score, empty table, 34 seconds | 0.8, against a limit of 4.5 |
| Highest score, hand passes | 39.6 |
| Hand recording replayed at the current limit | 4 separate crossings, then the held hand |
| Signal strength in the filmed tests | About −65 to −75 dBm |
| Signal strength target | −55 dBm or better |
| Firmware size on the ESP32 | About 960 KB of flash (73%) and 58 KB of RAM (17%) |

Both recordings were made on an earlier build with a lower limit. The dashed line is the NORMAL limit in the current firmware.

### Not yet proven

- **Reliability.** The planned test is 20 hand passes with at least 18 detected, then 5 empty minutes with no false alarm.
- **Weaker movement.** In a computer simulation with the current limits, 290 of 600 modelled hand passes were detected. The model includes weak passes, so faint movement can be missed.
- **Large objects.** A large test object scored lower than a hand on both beams (4.9 against 8.0), so the current rule cannot separate the two.
- **Outdoor use.** All tests so far were on a table indoors.

## 10. Known problems

| Problem | What is known | Planned fix |
| :--- | :--- | :--- |
| Small movements such as a cough can set it off | The direct signal is weak, so reflections from nearby bodies matter more | Improve the signal, then set the limits again |
| Weak signal at the remote | The antenna sits over perfboard copper, with wires behind it and batteries below. This is the suspected cause and is not confirmed | Move the batteries away, or refit the ESP32 with its antenna past the board edge |
| Status light is dark during HUMAN | In both clips it glows blue on Clear and is off on HUMAN. The firmware uses GPIO 21 for Clear and GPIO 19 for HUMAN, so the GPIO 19 output is not lighting the LED | Check the GPIO 19 wire and the LED module |
| Red LED channel is dead | It failed on two different pins | Replace the module |
| Calibration needs a quiet room | One session needed more than 10 attempts | Keep people still, or stand further back |

## 11. Build it and run it

**You need** the Arduino IDE, the ESP32 board package 3.x (3.3.11 was used), Adafruit GFX and Adafruit ST7735 and ST7789.

1. **Flash the remote.** Open [`RX_firmware`](../firmware/RX_firmware), choose "ESP32 Dev Module" and upload. On this board, hold BOOT until the screen goes blank.
2. **Find the addresses.** Each node prints its own address on the serial monitor at start-up.
3. **Set the addresses.** Put the node addresses into `TX_MACS` in `config.h`. Put the remote's address into `rxMAC` in [`TX_firmware.ino`](../firmware/TX_firmware/TX_firmware.ino).
4. **Flash the nodes.** Set `TX_ID` to 0, 1 or 2 before each upload.
5. **Check the channel.** `WIFI_CHANNEL` must match on every board.

**To run it:**

1. Put the remote at one end of a table and two nodes at the other end, 1.5 to 2 m away.
2. Raise the remote and keep its battery box away from the antenna.
3. Switch on both nodes, then the remote.
4. Take your place and stay still until the screen says **Clear**.
5. Move a hand through one beam.

If anything on the table moves, hold the red button for 1 second to calibrate again.

## 12. Battery safety

- Do not connect USB and battery power to the remote at the same time.
- Use two matching 18650 cells. This build currently has cells of different capacity, which is not good practice.
- No protection board is visible in the remote's battery path. Add one, or use protected cells, before leaving it unattended.
- Charge the 18650 cells outside the remote, in a proper Li-ion charger.
- Charge the nodes with the switch off, on a hard surface, with someone present.
- Measure the buck converter's output before connecting the ESP32.
- Stop using any cell that is swollen, hot or damaged.

## 13. Next steps

1. Bring both nodes to −55 dBm or better, then set the limits again.
2. Run the 20-pass and 5-minute reliability test and publish the count.
3. Repair the status light.
4. Move the remote to a printed case with the antenna clear of copper and batteries.
5. Test outdoors with real distances, wind and rain.
6. Collect large-animal data before making any claim about elephants.

## 14. How the photos and videos were edited

**Photos.** The hardware was cut out from the original phone photos and placed on a new background with added shadows. Colours were adjusted. On the remote, the worn edges of the black box were retouched, and the switched-off screen was replaced with an image drawn by the project's own firmware. The electronics were not changed.

**Live test videos.** The clips were cropped, brightened and steadied. A laptop screen in the background was blurred for privacy and the sound was removed. They play at real speed and the remote's screen is untouched.

**How-it-works animation.** This is an illustration, not a recording.

## References

- Espressif, [Wi-Fi Channel State Information](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/wifi.html#wi-fi-channel-state-information), ESP-IDF Programming Guide
- Espressif, [ESP-NOW](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/network/esp_now.html), ESP-IDF Programming Guide
