# Electrical wiring

This page explains how the ESP32 relay board, the motor control board, the switches and the motor are connected. The [main README](../../README.md) explains what the firmware does with them.

> [!CAUTION]
> **The whole motor control board is connected to mains, including its 12 V side and its "GND".** That covers the speed potentiometer (P1 to P3), the cover switch and the wires to terminals 6 and 7. **Never connect GND of the motor control board to GND of the ESP32.** There are about 85 V between them. A resistor divider between the two boards destroyed the op amps on the motor control board. The only permitted connection is the [optocoupler](#power-detection).

Contents: [Source documents](#source-documents) · [Wiring diagram](#wiring-diagram) · [Three voltage domains](#three-voltage-domains) · [Mains, start and stop](#mains-start-and-stop) · [Direction relays](#direction-relays) · [Power detection](#power-detection) · [Inputs and display](#inputs-and-display) · [Relay board](#relay-board) · [Protective earth](#protective-earth) · [Inside the control box](#inside-the-control-box) · [Working on the wiring](#working-on-the-wiring) · [Known limitation](#known-limitation-the-board-stops-reacting-after-many-fast-presses)

## Source documents

| Document | Content | Note |
|:--|:--|:--|
| [Service manual](044991-ServiceManual.pdf) | Theory and schematics of the SIEG FC350BJ/110V motor control board | Written by John Gerling (2009) for a mini mill with this board |
| [Lathe control wiring](Lathe%20control%20wiring.jpg) | How everything in the control box is connected | For reference only, use the [wiring diagram](#wiring-diagram) instead. The drawing is older than the optocoupler: it still has a resistor divider and a link from P3 to GND, which **destroyed the motor control board**. It also shows the 6 to 7 loop on NO of the discharge relay, but it is on NC. R1 to R4 in it are K1 to K4 |
| [Pin assignments](Lathe%20Controller%20Pin%20Assignments.jpg) | GPIO pins, switch contacts and wire colours | Matches the firmware |
| [Power detection](Lathe%20motor%20board%20power%20detection.jpg) | The optocoupler circuit | Replaces the divider at "B" in the wiring drawing |
| [Inline assembly](Power%20detection%20online%20assembly.jpg) | The optocoupler built into a cable | The numbers of pins 3 and 4 are swapped in the drawing, see [Cable](#cable) |
| Photos: [relay board](photo-relay-board.jpg), [control box](photo-control-box.jpg), [protective earth](photo-protective-earth.jpg) | The wiring as built, August 2025 | |

The diagrams on this page are redrawn from these documents, and corrected to match the lathe as it is built.

## Wiring diagram

![Complete wiring of the control box](wiring.svg)

This is the wiring as built. The following sections explain each part.

* Each box is one switch or relay with all its contacts. A dashed line connects the contacts that move together.
* The power switch, the emergency stop and the start/stop button have one pole for mains (red) and one for the signal to the ESP32 (blue).
* The direction selector is one rotary switch with three positions and two gangs. In neutral, both gangs are at GND. In forward, one gang puts 3.3 V on GPIO35, in reverse the other puts 3.3 V on GPIO36.
* The dashed orange line marks the isolation. Only switches, relays and the optocoupler reach across it, and none of them connects the two sides.

## Three voltage domains

| Domain | Where | Reference |
|:--|:--|:--|
| Mains and motor | L and N, terminals 1 to 5, relay contacts K1 to K3, motor | Mains |
| Low voltage of the motor control board | P1 to P3, terminals 6 and 7, potentiometer, cover switch, relay contact K4 | "GND" of that board. **Connected to mains** |
| Controller | 12 V and 5 V supplies, ESP32, display, light, Hall sensor, signal contacts of the switches | ESP32 GND |

### Why the two GNDs differ

The motor control board has a small transformer (TR1) for its low voltage, but that voltage is not isolated. The service manual (page 6) shows that the +12 V rail is tied to the plus output of the mains rectifier B1, because the current feedback needs it. So the "GND" of the board is always 12 V below the rectified mains, and moves up and down with it.

This fits the difference of about 85 V that was found on the lathe. With 120 V mains, the plus output of the rectifier follows the positive half waves of L. Measured against N, that is 85 V RMS, **with peaks of about 170 V**. This is a calculation from the schematic, not a measurement.

The manual also uses the name "PE" (power earth) for the minus side of the rectifier. **That is not the protective earth of the outlet, and not the bar marked "PE" on the lathe.** Never connect it to the chassis, to the board's GND or to the ESP32.

### Where the domains come close

* **Power switch, emergency stop and start/stop button** have mains on one pole and a 3.3 V signal on the other.
* **The relay board** has motor voltage and the 6 to 7 loop on the relay contacts, next to the ESP32.
* **The optocoupler cable** has mains potential on one end.

Keep the wires of the domains apart, and use insulation that is rated for mains on everything in the first two.

## Mains, start and stop

![Mains, start and stop circuit](mains-and-start.svg)

### Terminals of the motor control board

| Terminal | Name in the manual | Connected to |
|:--|:--|:--|
| 1 | Motor Neg | Direction relays: K1 NO and K2 NC |
| 2 | Motor Pos | Direction relays: K1 NC and K2 NO |
| 3 | AC neutral, pot switch | N |
| 4 | AC | L, through the power switch, the emergency stop (NC) and the fuse |
| 5 | Pot switch | Start/stop button (NO), whose other side is N |
| 6 | Motor switch | Relay K4, common contact |
| 7 | Motor switch, +15 V | Cover switch, then relay K4 |
| P1 | Speed, +12 V | Potentiometer, and the optocoupler through 1 kΩ |
| P2 | Speed, wiper | Potentiometer |
| P3 | Speed, board GND | Potentiometer, and the optocoupler |

### Start

1. In the original machine, a switch in the speed potentiometer connects terminals 3 and 5, so the machine only starts from speed 0. Here the start/stop button takes the place of that switch.
2. While the button is pressed, the transformer and the rectifier get power through terminal 5.
3. The board now has its ±15 V. If the loop from 7 to 6 is closed, current flows through the coils of RL1 and RL2.
4. RL2 closes. It bridges the button, so the board stays on after the button is released. RL1 connects the motor supply to terminal 2.

This is why the firmware cannot prevent a start, and why a very short press may not start the engine: the board needs time to charge its capacitors and to pull in RL2.

**Starting at the set speed is deliberate.** The original machine only started after the speed was turned down to 0 each time, which was very annoying in use. Removing that interlock was one of the goals of this project: the button starts the spindle at the speed that is set.

> [!WARNING]
> The spindle can therefore start at full speed. Check the speed setting before you press the button.

### Stop

Whatever opens the loop from 7 to 6 switches the board off, because RL1 and RL2 drop out:

* **Relay K4** (GPIO21, `O_ENGINE_DISCHARGE`), when the controller stops the engine. The firmware calls it the discharge relay, but it does not discharge anything, it opens this loop.
* **The cover switch**, when the cover is opened. The controller gets no signal for that. It only sees that the power is gone, and logs `Engine lost power without a stop request`.
* **RL3 on the board**, when it detects an overload.

While the button is held, terminal 5 stays connected to N. RL1 is open, but the board still has power and would switch on again. For this reason the firmware keeps K4 active until the button was released.

### Contact of K4

| | Loop is on | Relay off, or controller without power | To stop the engine, the firmware must |
|:--|:--|:--|:--|
| **As built** | NC | Loop closed. The motor control board can start and stay on | switch K4 **on**, which it does |
| **Original intent**, as in the drawing | NO | Loop open. The motor control board cannot stay on | switch K4 **off**, which it does **not** do today |

The original intent is the safer design: without the controller, the engine could not run. As built, the start button works even if the controller has no power, and then only the emergency stop, the power switch and the cover switch stop the engine.

> [!CAUTION]
> **Wiring and firmware must match. Never change only one of them.** With the current firmware and the loop on NO, the engine would not stay on after a normal start. It could stay on only while the firmware tries to stop it, also when it handles an emergency stop. To use NO, the firmware has to invert GPIO21 first, and both have to be tested together with the motor disconnected.

### Emergency stop and power switch

Both are in series in the L wire to terminal 4. The emergency stop therefore cuts the supply of the motor control board directly, without the ESP32.

> [!WARNING]
> The 12 V and 5 V supplies are connected **before** the power switch and the emergency stop. This is by design, so that the display always shows the state of the machine. It also means that the ESP32 and the supplies are live whenever the lathe is plugged in. N also stays connected. Unplug the lathe before you open the box.

## Direction relays

![Direction relays](direction-relays.svg)

| Relay | GPIO | Name in the code | Contacts used |
|:--|:--|:--|:--|
| K1 | 19 | `O_SPINDLE_DIRECTION_SWITCH_A` | C, NO, NC |
| K2 | 18 | `O_SPINDLE_DIRECTION_SWITCH_B` | C, NO, NC |
| K3 | 5 | `O_SPINDLE_OFF` | C, NO |
| K4 | 21 | `O_ENGINE_DISCHARGE` | C, NC, see [Contact of K4](#contact-of-k4) |

The GPIO numbers follow from what the firmware does with each relay. They differ from the vendor's schematic, see [Relay board](#relay-board).

![Terminals of the relay board with all wires](photo-relay-board.jpg)

In the photo, the black wires at K1 and K2 come from terminal 1 and the red ones from terminal 2, as the drawing requires.

| Selector | K1 | K2 | K3 | M− | M+ |
|:--|:--|:--|:--|:--|:--|
| Forward | off | off | **on** | Terminal 2 | Terminal 1 |
| Reverse | **on** | **on** | **on** | Terminal 1 | Terminal 2 |
| Neutral | off | off | off | Terminal 2 | Disconnected |

* If only one of K1 and K2 switches, both motor wires are on the same terminal. The motor stops, and the board is not shorted.
* In forward, M+ is on the *negative* terminal 1. The photo has a red wire at the common contact of K1 (M−) and a black one at K3 (M+). So by colour, red is positive in forward, and only the labels M+ and M− are the other way round.
* After a reset all relays are off. K3 disconnects the motor, but the board stays on.

**The relays must not switch under load.** The motor voltage is rectified mains, with peaks of about 170 V. The relays on the board are marked 10 A at 24 V DC. An arc at a much higher DC voltage may not go out, and can weld or burn the contacts. This is why the firmware waits until the board has no power, and why the power detection has to be reliable.

## Power detection

> [!CAUTION]
> **The two GNDs must never be connected, not even for a moment and not through a resistor.** "GND" of the motor control board (P3) carries mains voltage against the ESP32 GND. A connection causes **catastrophic damage**: it has already destroyed the op amps of one motor control board. It can also destroy the ESP32 and put mains voltage on everything that is connected to it, including a computer on its USB port. The optocoupler is what keeps the two sides apart. Do not replace it with a divider, a level shifter or a shared GND wire.

The firmware has to know whether the motor control board has power. P1 has 12 V as long as the board is on, so that is what it checks, through a PC817 optocoupler.

![Power detection circuit and cable](power-detection.svg)

| Board | LED | Transistor | GPIO27 | Firmware |
|:--|:--|:--|:--|:--|
| On | On, about 11 mA: (12 V − 1.2 V) / 1 kΩ | Conducts | Low | Engine has power |
| Off | Off | Blocks | High, through 10 kΩ | Engine has no power |

The potentiometer stays connected to P1, P2 and P3 as before.

### Pull-up and pull-down

The notes in the drawing say that the pin should be configured with the internal pull-up. The firmware uses the internal **pull-down** instead, together with the external 10 kΩ to 3.3 V. That is the safer choice: if the signal or the 3.3 V wire breaks, the pin goes low and the firmware assumes that the board has power.

The price is a lower high level. The internal pull-down is about 45 kΩ (typical), which gives 3.3 V × 45 / 55 = 2.7 V. The ESP32 needs at least 2.5 V (0.75 × 3.3 V, [datasheet](https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf)). If the detection is ever unreliable with the engine off, 4.7 kΩ instead of 10 kΩ raises the level to 3.0 V.

### What happens if it fails

| Fault | The firmware sees | Result |
|:--|:--|:--|
| Signal or 3.3 V wire broken | Has power | Safe. The direction relays do not switch |
| Wire to P1, P3 or ESP32 GND broken, 1 kΩ open, LED defective | **No power** | **Not safe.** The direction relays can switch under load, and the button cannot stop the engine |

The firmware cannot detect the second case. If the motor runs and the motor symbol on the display is not green, press the emergency stop, unplug the lathe and check this cable.

### Cable

The parts are soldered into the cable and covered with heatshrink, as in the lower part of the diagram.

* **Pin 1 has the dot. Pin 4 is opposite pin 1, and pin 3 is opposite pin 2.** The hand drawing has the numbers 3 and 4 the other way round, but its wires are in the right place: the 10 kΩ resistor and the GPIO wire are opposite pin 1.
* The side with P1 and P3 is connected to mains. Cover each joint and resistor with its own heatshrink, then the whole assembly.
* Keep the wires of the two sides apart up to the plugs, and make sure that the two ends cannot be swapped.
* Do not add anything else that connects the two sides, such as a shield or a shared GND wire.

## Inputs and display

The signal contacts connect each pin to ESP32 GND or 3.3 V. The colours are copied from the pin assignments, where b is probably blue and bl black.

| GPIO | Signal | Wiring | Active | Colour |
|:--|:--|:--|:--|:--|
| 4 | Power switch | Second pole, NO to GND | low | g1 |
| 34 | Emergency stop | Second pole: C to the pin, NC to GND, NO to 3.3 V | high | y1 (3.3 V: r1) |
| 39 | Start/stop button (Energize) | Second pole: C to the pin, NO to GND, NC to 3.3 V | low | g2 |
| 36 | Selector, reverse | C1 to the pin, NC1 to GND, NO1 to 3.3 V | high | b1 |
| 35 | Selector, forward | C2 to the pin, NC2 to GND, NO2 to 3.3 V | high | bl1 |
| 22 | Light ("A" in the drawing) | First pole of the light switch, to GND in both on positions | low | bl2 |
| 27 | Power detection ("B" in the drawing) | [Optocoupler](#power-detection) | low | y2 |
| 33 | Hall sensor | Open collector output, pulled up to 3.3 V inside the ESP32. The sensor runs on 5 V | low | y |
| 2 | Backlight switch | One pole, to 3.3 V when on | high | |
| 23 | Lubrication switch | One pole, to GND in On and in Auto | low | |

GPIO34, 35, 36 and 39 have no pull resistors. Their switches connect them to either GND or 3.3 V, so they float only while a contact moves or if a wire breaks.

**Light:** the second pole of the light switch connects 5 V to the wire W in one position and to Y in the other. The third wire, G, is GND.

**Backlight:** a switch with two poles. One switches the +12 V side of the LED strip, the other connects GPIO2 to 3.3 V. The ESP32 must see a low level on GPIO2 when it goes into upload mode, so **the firmware cannot be uploaded while the backlight is on**.

**Lubrication:** a switch with two poles and the positions On, Off and Auto. One pole feeds the 12 V solenoid, whose other side is at GND. The other pole pulls GPIO23 low in On and in Auto, so the display shows the same for both.

* **On** connects the solenoid to +12 V.
* **Auto** is planned, but not wired yet. It will switch the solenoid on while the spindle is running. Until then the solenoid stays off in Auto, although the display shows lubrication as on.

**Supplies:** the 12 V supply powers the relay board, the LED strip and the solenoid. The 5 V supply powers the light and the Hall sensor. The GND of both supplies is the ESP32 GND. Both supplies must be isolated from mains.

| Display | CLK | CS | DC (DS in the notes) | DIN / MOSI | BL | RST |
|:--|:--|:--|:--|:--|:--|:--|
| GPIO | 14 | 15 | 12 | 13 | 32 | 26 |
| Colour | bl | r | g | b | y | bl |

## Relay board

The controller is a [LilyGo T-Relay](https://github.com/Xinyuan-LilyGO/LilyGo-T-Relay) with an ESP32 and four relays. These pins are used, checked against the [vendor's schematic](https://github.com/Xinyuan-LilyGO/LilyGo-T-Relay/blob/main/Schematic/T_Relay4_ESP32.pdf) of July 2021:

| Pins of header P5 | GPIO | Pins of header P5 | GPIO |
|:--|:--|:--|:--|
| 1, 3 | GND | 2, 4 | 3.3 V |
| 5 | 14, display CLK | 6 | 2, backlight switch |
| 7 | 15, display CS | 8 | 4, power switch |
| 9 | 12, display DC | 10 | 33, Hall sensor |
| 11 | 32, display LED | 12 | not connected |
| 13 | 35, selector forward | 14 | 34, emergency stop |
| 15 | 39, start/stop button | 16 | 36, selector reverse |
| 17 | 13, display MOSI | 18 | GND |
| 19 | 26, display RESET | 20 | 27, power detection |
| 21 | 22, light | 22 | 23, lubrication |

**Every input and every display pin is on this header**, so an unmodified board can be used. GPIO5, 18, 19 and 21 are not on the header, they drive the relays on the board.

> [!NOTE]
> **Check which relay is which before you wire a new board.** On this lathe, K1 to K4 are on GPIO19, 18, 5 and 21. In the vendor's schematic they are on GPIO21, 19, 18 and 5. Go by the GPIO number, not by the K number.

## Protective earth

Green wires run from the bar marked "PE" on the lathe, and one is screwed to the metal of the control box.

![Bar for the protective earth, with green wires](photo-protective-earth.jpg)

## Inside the control box

![Inside of the control box](photo-control-box.jpg)

The power supply is on the left. The motor control board is the green board on the right, with its yellow transformer. The box is partly lined with copper foil. The foil conducts, so keep it away from all mains parts and from both circuits.

## Working on the wiring

1. Unplug the lathe. The power switch and the emergency stop are not enough, see above.
2. Wait for the capacitors to discharge, then check with a meter that there is no voltage between terminals 1 to 7 and P1 to P3.
3. The service manual recommends battery operated meters, and an isolated oscilloscope. The ground clip of a normal oscilloscope is connected to earth and causes a short circuit on this board.

After any change, and before you plug the lathe in again, check with an ohmmeter:

- [ ] No connection between P3 and ESP32 GND, nor between P1 and 3.3 V or GPIO27
- [ ] No connection between ESP32 GND and L, N or any of the terminals 1 to 7
- [ ] No connection between the chassis and any of the terminals 1 to 7
- [ ] A good connection between the earth pin of the plug, the bar marked "PE" on the lathe and the metal of the control box
- [ ] Emergency stop pressed: no connection between terminal 4 and L, with the power switch on

Then do the first test with the motor disconnected, with the checklist in [`test/README.md`](../../test/README.md#what-they-cannot-show).

## Known limitation: the board stops reacting after many fast presses

After many fast presses of the start/stop button, the motor control board can stop reacting until main power is switched off and on. It never happened while the engine was on, and not in normal use.

The likely cause is on the motor control board, not in the firmware, whose log shows every press. This is an explanation from the schematic, it was not measured:

* Each press switches the ±12 V supply of the board on, and each release switches it off. The large capacitors of the supply never charge or discharge completely in between, so the op amps start from an undefined state.
* One of them (IC3B) drives the overload relay RL3 through a diode, with a capacitor at the coil. A short wrong pulse charges the capacitor, and it keeps RL3 active.
* While RL3 is active, the coils of RL1 and RL2 get no current, so the board cannot stay on.

Switch main power off, wait a few seconds and switch it on again.
