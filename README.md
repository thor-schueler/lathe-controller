<h1 align="center">Lathe Controller</h1>

<p>
  Firmware for an ESP32 based controller for a HF 7x10 mini lathe. It extends the original motor controller with a spindle speed readout, new controls and a colour display, and it makes sure that the direction of the spindle is never switched while the motor control board has power.
</p>

<p align="center">
  <img src="assets/docs/screen-running.png" width="200" alt="Display with the spindle running forward at 859 RPM">
  &nbsp;
  <img src="assets/docs/screen-warning.png" width="200" alt="Display with the warning that a direction change is pending">
  &nbsp;
  <img src="assets/docs/screen-emergency.png" width="200" alt="Display during an emergency shutdown"><br>
  <sub>Running forward, a direction change waiting for the engine to be switched off, and an emergency shutdown.<br>The pictures were drawn by the firmware in the simulator used for the tests, so the colours on the real display can differ.</sub>
</p>

<p align="center">
  <a href="#safety">Safety</a> &middot;
  <a href="#features">Features</a> &middot;
  <a href="#how-it-works">How it works</a> &middot;
  <a href="#operation">Operation</a> &middot;
  <a href="#hardware">Hardware</a> &middot;
  <a href="#building-the-firmware">Firmware</a> &middot;
  <a href="#serial-log">Serial log</a> &middot;
  <a href="#troubleshooting">Troubleshooting</a> &middot;
  <a href="#repository-layout">Layout</a> &middot;
  <a href="#to-be-confirmed">To be confirmed</a>
</p>

---

> [!NOTE]
> **Status:** the version is 0.99.0. The changes since the release [v0.99.0](https://github.com/thor-schueler/lathe-controller/releases/tag/v0.99.0) are being tested on the lathe. Run the [checklist](test/README.md#what-they-cannot-show) with the motor disconnected before you use a build of `master`.

## Safety

> [!WARNING]
> This is a hobby project for one particular lathe. It is not a certified safety device. The motor control board carries dangerous voltages. Disconnect the lathe from mains before you work on the wiring, and let the capacitors on the board discharge.

* **The emergency stop does not depend on this firmware.** It cuts the motor control directly in hardware. The signal to the ESP32 is only there so that the controller can show the shutdown and put the relays into a safe state. Keep it that way if you build your own.
* **The start button does not depend on it either.** It powers up the motor control board directly. The firmware only notices that the board has power. It cannot prevent a start.
* **Neutral does not stop a running spindle.** A change of the selector, also to neutral, only takes effect once the engine was switched off. Use the start/stop button to stop.
* **A normal stop needs the controller.** It is the firmware that switches the discharge relay when the button is pressed. If the controller has no power or does not react, use the emergency stop.
* **Never connect GND of the motor control board to GND of the ESP32.** The low voltage side of that board is connected to mains, with about 85 V between the two GNDs. The only connection for signals is an optocoupler, see [Power detection](docs/electrical/README.md#power-detection).
* **The controller is live whenever the lathe is plugged in.** Its supplies are connected before the power switch and the emergency stop, so that the display always shows the state of the machine.
* **Some points of the wiring are still open.** Read [Electrical wiring](docs/electrical/README.md) and its [open questions](docs/electrical/README.md#open-questions) before you wire a lathe.

## Features

* **Spindle speed.** Measured with a Hall sensor, from 20 RPM up, and shown as large digits and as a bar.
* **Start and stop with a single button.** The controller detects whether the motor control board has power, and decides from that what a press means.
* **Forward, neutral and reverse.** The direction relays never switch under load. A change made while the engine is on is kept, shown as a warning and carried out after the engine was switched off.
* **Emergency shutdown.** Discharges the motor control board, switches off the common relay and fills the display with a warning.
* **Overload detection.** Notices when the motor control board loses power without a stop request.
* **Status display.** Main power, engine, direction, lubrication, backlight and light.
* **Serial log** of everything the controller does.
* **Tests on a PC.** The real firmware runs against a simulated lathe, see [`test`](test/README.md).

## How it works

```mermaid
flowchart LR
    BTN["Start/stop button"] -- "powers up" --> MCB["Motor control board"]
    ESTOP["Emergency stop"] -- "cuts the motor control" --> MCB
    BTN --> FW
    ESTOP -- "signal only" --> FW
    SW["Direction selector, main power,<br/>light, backlight, lube"] --> FW
    HALL["Hall sensor on the spindle"] --> FW
    MCB -- "has power, through an optocoupler" --> FW
    subgraph CTRL["Controller (this repository)"]
        FW["ESP32 firmware"] --> RELAY["4 relays"]
        FW --> LCD["TFT display"]
    end
    RELAY -- "discharge, direction A and B, common" --> MCB
    MCB --> MOTOR["Motor"]
```

The firmware runs three tasks and a timer:

| Part | Interval | What it does |
|:--|:--|:--|
| Input task | 5 ms | Reads and debounces all inputs, drives the relays. It never waits for anything, so the controls always react. A watchdog restarts the ESP32 if this task hangs for 5 s |
| RPM task | 10 ms | Calculates the speed from the last pulses |
| Display task | 100 ms | Draws whatever has changed |
| Hall sensor timer | 25 µs | Samples the Hall sensor and stores the time of each pulse |

### Start and stop

What a press does depends on whether the motor control board had power **when the press began**:

| Board | Press | Result |
|:--|:--|:--|
| No power, main power on | Start | The button powers up the board directly. The controller leaves the relays alone and waits up to 10 s for the board to get power |
| No power, main power off | Ignored | Only logged |
| Has power | Stop | The discharge relay is on until the board has had no power and the button was released for 0.5 s. If the board does not switch off, the controller gives up 10 s after the press. While the button is held the relay always stays on, as the button would power up the board again |
| Is being switched off | Ignored | The discharge relay stays on, so the board does not power up again. A new start is possible 0.5 s after the last press |

So a double tap always ends with the engine off, whether it was on or off before.

### Direction

The three relays for the direction follow the selector:

| Selector | Direction A (GPIO19) | Direction B (GPIO18) | Common (GPIO5) |
|:--|:--|:--|:--|
| Forward | off | off | **on** |
| Neutral | off | off | off |
| Reverse | **on** | **on** | **on** |

They only switch if all of this is true:

* the motor control board has had no power for at least 250 ms, or 0.5 s after a stop with the button,
* no start or stop is in progress and the button is not pressed,
* there is no emergency shutdown.

Until then the change is pending. The display shows the warning if the engine is the reason for that. Putting the selector back cancels the change.

### Reset while the engine is on

A reset of the ESP32 drops all relays, so the motor stops, but the motor control board keeps its power. The controller notices that when it starts, and switches off the board. Then the direction relays follow the selector again, and the engine stays off until the start button is pressed.

### Emergency shutdown

1. The input is accepted after 20 ms. The discharge relay switches on and the display shows the emergency screen.
2. After 1 s the common relay switches off. This is the only case in which a relay other than the discharge relay may switch while the board has power.
3. When the emergency stop is released, the display returns to normal. If the board still has power at that point, it is discharged first. Then the common relay follows the selector again.
4. The engine stays off until the start button is pressed.

### Speed

The sensor gives one pulse per revolution. A pulse counts if the signal is low for three samples in a row (75 µs), which filters out short spikes. The speed is the average over the last 12 pulses, going back no more than 3 s, so 20 RPM is the lowest speed that can be shown. When the last two revolutions both differ from the average by more than 10%, only those count, so the display follows a spindle that is braked. The display follows when the speed changes by more than 10 RPM, and returns to 0 when the next pulse is overdue.

## Operation

| Area | Meaning |
|:--|:--|
| Digits | Spindle speed in RPM |
| Bar below | The same as a bar. The sections are full at 100, 500, 1000, 1500, 2000 and 2500 RPM |
| Power symbol | Main power is on |
| Motor symbol | The motor control board has power |
| Upper arrow, dot, lower arrow | Forward, neutral, reverse |
| Spray can, sunrise, light bulb | Lubrication, backlight, light |
| Red area on the left | A direction change is waiting. Switch off the engine to carry it out |

Green means on, yellow means off. The controller only shows lubrication, backlight and light, it does not switch them. "Backlight" is the state of a switch on the lathe, the display itself is always lit.

To change the direction, press the start/stop button to stop the engine, turn the selector, and start again. If you turn the selector first, the warning appears and the change happens after the stop.

## Hardware

> [!IMPORTANT]
> **[Electrical wiring](docs/electrical/README.md)** has the schematics and explains the wiring in detail: mains, start and stop, the direction relays, the isolated power detection and the inputs. Read it before you touch the wiring.
>
> The relay board in my lathe was modified by hand. The pins below are the ones the firmware uses. Everything marked "vendor" describes the original board and may not match the modified one.

| Part | Description |
|:--|:--|
| Controller | [LilyGo T-Relay](https://github.com/Xinyuan-LilyGO/LilyGo-T-Relay), the version with an ESP32 and four relays, **modified**. Vendor: ESP32-WROVER module, 5 V relays driven through optocouplers, 12 to 24 V supply ([schematic](https://github.com/Xinyuan-LilyGO/LilyGo-T-Relay/blob/main/Schematic/T_Relay4_ESP32.pdf), [pin map](https://github.com/Xinyuan-LilyGO/LilyGo-T-Relay/blob/main/image/T-Relay-en.jpg)) |
| Display | 240 × 320 SPI TFT with an ILI9341 controller, used in portrait |
| Speed sensor | Hall sensor and one magnet on the spindle. The output goes low when the magnet passes |
| Controls | Start/stop button, direction selector with forward, neutral and reverse, emergency stop, switches for main power, light, backlight and lubrication |
| Motor control | The original motor control board of the lathe, see the [service manual](docs/electrical/044991-ServiceManual.pdf) of the SIEG FC350BJ |
| Power detection | PC817 optocoupler between the motor control board and the ESP32 |

### Relays

| GPIO | Name in the code | Relay on my board | Purpose |
|:--|:--|:--|:--|
| 21 | `O_ENGINE_DISCHARGE` | K4 | Opens the loop between terminals 6 and 7 of the motor control board, which switches it off. The loop is on the NC contact, see [Contact of R4](docs/electrical/README.md#contact-of-r4) before you change the wiring or this output |
| 19 | `O_SPINDLE_DIRECTION_SWITCH_A` | K1 | Direction, on in reverse |
| 18 | `O_SPINDLE_DIRECTION_SWITCH_B` | K2 | Direction, on in reverse |
| 5 | `O_SPINDLE_OFF` | K3 | Common. On in forward and reverse, off in neutral |

On the vendor's board, GPIO21, 19, 18 and 5 drive K1 to K4 in this order. Mine differs, see [Direction relays](docs/electrical/README.md#direction-relays).

All outputs are active high: high energizes the relay coil. The contacts are described in [Direction relays](docs/electrical/README.md#direction-relays). The ESP32 pulls GPIO5 high while it resets, so the common relay may click briefly when the controller starts. The firmware switches all relays off as its first step.

### Inputs

All inputs are 3.3 V. The ESP32 does not tolerate 5 V on its pins.

| GPIO | Name in the code | Signal | Active | Pull | If the wire breaks |
|:--|:--|:--|:--|:--|:--|
| 4 | `I_MAIN_POWER` | Main power | low | internal up | Main power off |
| 34 | `I_EMS` | Emergency stop | **high** | none | Undefined, the pin floats |
| 39 | `I_ENERGIZE` | Start/stop button | low | none | Undefined, the pin floats |
| 35 | `I_FOR_F` | Selector in forward | high | none | Undefined, the pin floats |
| 36 | `I_FOR_B` | Selector in reverse | high | none | Undefined, the pin floats |
| 27 | `I_CONTROLBOARD_DETECT` | Motor control board has power | low | internal down, external 10 kΩ up | Signal or 3.3 V wire: reads as "has power", so the direction relays do not switch. Other wires: reads as "no power", see [What happens if it fails](docs/electrical/README.md#what-happens-if-it-fails) |
| 33 | `I_SPINDLE_PULSE` | Hall sensor | low | internal up | Speed reads 0 |
| 22 | `I_LIGHT` | Light | low | internal up | Light off |
| 2 | `I_BACKLIGHT` | Backlight | high | internal down | Backlight off |
| 23 | `I_LUBE` | Lubrication | low | internal up | Lubrication off |

The ESP32 has no internal pull resistors on GPIO34, 35, 36 and 39. There are no external ones either: each switch connects its pin to either 3.3 V or GND. So these inputs are only defined as long as the wiring is intact. The hardware emergency stop does not depend on GPIO34.

A new level is accepted after 50 ms, except for the emergency stop (20 ms on, 150 ms off) and the button (20 ms pressed, 50 ms released). All times are at the top of [`controller.h`](src/controller/controller.h).

### Display connection

| Display | GPIO |
|:--|:--|
| CS | 15 |
| DC/RS | 12 |
| RESET | 26 |
| SDI/MOSI | 13 |
| SCK | 14 |
| LED | 32 |
| VCC | 3.3 V |
| GND | GND |

The firmware never reads from the display, so SDO/MISO stays unconnected. The SPI clock is 8 MHz. The pins and the clock are defined in [`mcu_spi_magic.h`](src/display_spi/mcu_spi_magic.h).

### Pins with a special role at startup

The ESP32 reads some pins during a reset, see [Boot Mode Selection](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html):

* **GPIO2 (backlight switch)** must not be high when the bootloader starts. Switch the backlight off before you upload, otherwise the upload can fail to connect.
* **GPIO12 (display DC/RS)** selects the voltage of the flash memory and must be low. Do not add a pull-up to it.

GPIO16 and 17 are used by the PSRAM of the WROVER module. GPIO25 drives an LED on the vendor's board, which the firmware does not use.

## Building the firmware

The firmware is an Arduino sketch. `lathe-controller.ino` is an empty stub, the entry point is [`main.cpp`](main.cpp).

| Requirement | Version |
|:--|:--|
| Board package | [ESP32 Arduino core](https://github.com/espressif/arduino-esp32) **3.3.8**, board *ESP32 Dev Module* (`esp32:esp32:esp32`) |
| Libraries | None besides the ones in the core |
| Partition table | [`partitions.csv`](partitions.csv), with 2 MB for the application |
| Python | 3, for the build number |
| Folder name | `lathe-controller`, the same as the `.ino` file |

### Visual Studio Code

[`.vscode/arduino.json`](.vscode/arduino.json) has the board settings for the Arduino extension, and works out the build number before each build. For that, `python.exe` must be found. Change `port` to the serial port of your adapter.

### Arduino CLI

Install the core once:

```
arduino-cli config init
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32@3.3.8
```

Then compile and upload. `build_number.py` works out the build number, so run it before every build. It needs a full git clone. Replace `COM3` with your port:

```
git clone https://github.com/thor-schueler/lathe-controller.git
python3 lathe-controller/build_number.py
arduino-cli compile --fqbn esp32:esp32:esp32:PSRAM=enabled,PartitionScheme=custom --build-property upload.maximum_size=2097152 lathe-controller
arduino-cli upload --fqbn esp32:esp32:esp32:PSRAM=enabled,PartitionScheme=custom -p COM3 lathe-controller
```

### Uploading

The vendor's board has no USB to serial converter. Its USB-C connector carries the serial signals directly, and LilyGo sells the T-U2T adapter for it. A plain USB cable only supplies power.

Stop the engine and switch off the lathe before you upload, because the relays drop out when the ESP32 resets.

The [releases](https://github.com/thor-schueler/lathe-controller/releases) have a compiled `lathe-controller.ino.merged.bin`. It contains everything, including the bootloader and the partition table, and can be written with [esptool](https://docs.espressif.com/projects/esptool/en/latest/esp32/):

```
esptool --chip esp32 --port COM3 write-flash 0x0 lathe-controller.ino.merged.bin
```

### Tests

The firmware can be tested on a PC, without an ESP32 or a lathe. You need CMake, Python 3 and a C++20 compiler:

```
cd test
cmake --workflow --preset test
```

GitHub runs the tests on Linux and Windows and compiles the firmware for every pull request. [`test/README.md`](test/README.md) explains how it works, and has the checklist for what can only be tested on the lathe.

### Versions and releases

A version looks like `0.99.0.12+a1b2c3d`. It is the first line of the serial log.

* `0.99.0` is the major, minor and patch version from `version.h`. Only a release changes it.
* `12` is the build number: the number of git commits since that version was set. The commit that sets the version is build 0. Two branches can share a number, so check the commit as well.
* `a1b2c3d` is the git commit. A `*` after it means that the build had uncommitted changes.

`build_number.py` writes the build number and commit to `version_build.h`, which git ignores.

`release.py` sets the version. It raises the part you name, sets the parts after it to 0 and commits `version.h` with a message such as `chore(release): 1.0.0`. It never pushes. To release through a pull request:

1. Run `python release.py major` on a branch, or `minor` or `patch`. It does not create a tag there, because merging can create a different commit.
2. Merge the pull request, update `master` and run `python release.py tag`. It tags the commit that brought the new version into `master`, such as `v1.0.0`.
3. Push the tag with the command that it prints.

To build a release, check out its tag first, such as `git checkout v1.0.0`.

## Serial log

The controller logs to the serial port at **115200 baud**. Each line has the time since the start and a level:

```
; 12.345 s [INFO] Start requested. Waiting for engine to energize...
; 12.390 s [INFO] Engine is now energized.
```

It logs the version, the memory and the state of all inputs when it starts, and from then on every change. Logging never holds up the relays. If the serial port cannot keep up, lines are dropped and their number is logged.

The status is logged once per change, half a second after everything has settled. In the status lines, `Denergize Relay: Open` means that the discharge relay is on.

## Troubleshooting

| Symptom or log line | What to check |
|:--|:--|
| `Engine was not energized after waiting for 10sec` | The board did not power up after a start press, or the detection on GPIO27 does not see it |
| `Engine was not de-energized after waiting for 10sec` | The discharge relay does not switch off the board, or GPIO27 always reads low |
| The engine does not start, and `Engine was not energized` follows | Look at the length of the press in `Start/stop button released after`. The controller notices 20 ms, the motor control board can need more. If long presses do not help either, switch main power off and on |
| `Engine lost power without a stop request` | Overload, or the cover was opened: its switch turns off the motor control board. Can be followed by a normal start |
| `Start/stop button ignored` | The rest of the line has the reason: main power is off (GPIO4 is high), or the engine is just being stopped. Wait 0.5 s before you start again |
| The direction does not change | Switch off the engine. If the motor symbol stays green, check the detection on GPIO27 |
| The display stays on the emergency screen | GPIO34 is high. Check the emergency stop and its wiring |
| The speed stays at 0 | Check the Hall sensor, the distance to the magnet and GPIO33. It must go low once per revolution |
| The speed is too high by a fixed factor | More than one magnet passes the sensor |
| The display stays dark or white | Check the display wiring and its 3.3 V supply. The log shows whether the controller got past `SPI display init complete` |
| The upload does not connect | Check the adapter and the port, and switch off the backlight (GPIO2) |

## Repository layout

| Path | Content |
|:--|:--|
| [`main.cpp`](main.cpp) | Entry point: starts the log and the controller |
| [`src/controller`](src/controller) | Inputs, relays, engine logic and speed measurement. The pins and times are in `controller.h` |
| [`src/controller_display`](src/controller_display) | The screens, with the icons, digits and bar as image data |
| [`src/display_spi`](src/display_spi) | ILI9341 driver and the display pins |
| [`src/logging`](src/logging) | Serial logger |
| [`test`](test) | Tests and the simulated lathe |
| [`assets`](assets) | The source images of the display |
| [`assets/docs`](assets/docs) | Screenshots used in this README |
| [`docs/electrical`](docs/electrical/README.md) | Schematics and description of the wiring |
| [`version.h`](version.h), [`build_number.py`](build_number.py), [`release.py`](release.py) | Version number, see [Versions and releases](#versions-and-releases) |
| [`partitions.csv`](partitions.csv) | Partition table |
| [`.github/workflows`](.github/workflows) | Tests and firmware build on GitHub |

## To be confirmed

These points are open until they were checked on the lathe. The open points of the wiring are in [Electrical wiring](docs/electrical/README.md#open-questions).

- [ ] The changes that were made to the T-Relay board
- [ ] Whether a change to neutral should stop a running spindle. Today it does not
- [ ] Whether the real motor control board behaves like the simulated one: the button powers it up directly, and the discharge relay switches it off in about 30 ms. With the motor disconnected, it took up to about 0.5 s on the lathe
- [ ] Why the motor control board can stop reacting to the button after many fast presses, until main power is switched off and on

## License

[MIT](LICENSE) &copy; Thor Schueler
