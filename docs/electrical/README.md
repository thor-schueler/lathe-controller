# Electrical wiring

This page explains how the ESP32 relay board, the motor control board, the switches and the motor are connected. The [main README](../../README.md) explains what the firmware does with them.

> [!CAUTION]
> **The whole motor control board is connected to mains, including its 12 V side and its "GND".** That covers the speed potentiometer (P1 to P3), the cover switch and the wires to terminals 6 and 7. **Never connect GND of the motor control board to GND of the ESP32.** There are about 85 V between them. A resistor divider between the two boards destroyed the op amps on the motor control board. The only permitted connection is the [optocoupler](#power-detection).

Contents: [Source documents](#source-documents) · [Three voltage domains](#three-voltage-domains) · [Mains, start and stop](#mains-start-and-stop) · [Direction relays](#direction-relays) · [Power detection](#power-detection) · [Inputs and display](#inputs-and-display) · [Protective earth](#protective-earth) · [Inside the control box](#inside-the-control-box) · [Working on the wiring](#working-on-the-wiring) · [Open questions](#open-questions)

## Source documents

| Document | Content | Note |
|:--|:--|:--|
| [Service manual](044991-ServiceManual.pdf) | Theory and schematics of the SIEG FC350BJ/110V motor control board | Written by John Gerling (2009) for a mini mill with this board |
| [Lathe control wiring](Lathe%20control%20wiring.jpg) | How everything in the control box is connected | The original drawing, **outdated in three places**. Use the [annotated copy](#annotated-wiring-drawing) |
| [Pin assignments](Lathe%20Controller%20Pin%20Assignments.jpg) | GPIO pins, switch contacts and wire colours | Matches the firmware |
| [Power detection](Lathe%20motor%20board%20power%20detection.jpg) | The optocoupler circuit | Replaces the divider at "B" in the wiring drawing |
| [Inline assembly](Power%20detection%20online%20assembly.jpg) | The optocoupler built into a cable | The numbers of pins 3 and 4 are swapped in the drawing, see [Cable](#cable) |
| Photos: [relay board](photo-relay-board.jpg), [control box](photo-control-box.jpg), [protective earth](photo-protective-earth.jpg) | The wiring as built, August 2025 | |

The diagrams on this page are redrawn from these documents. Where the documents disagree with each other or with the firmware, the text says so.

### Annotated wiring drawing

![Wiring drawing with three corrections](lathe-control-wiring-annotated.jpg)

1. **The link from P3 to GND is removed.** It belonged to the original design, together with the divider, and destroyed the motor control board. Never add it again.
2. **The divider (90k and 30k) is removed.** "B" now comes from the [optocoupler](#power-detection).
3. **The 6 to 7 loop is on the NC contact of R4**, not on NO. The [photo of the relay board](#direction-relays) confirms it. See [Contact of R4](#contact-of-r4).

## Three voltage domains

| Domain | Where | Reference |
|:--|:--|:--|
| Mains and motor | L and N, terminals 1 to 5, relay contacts R1 to R3, motor | Mains |
| Low voltage of the motor control board | P1 to P3, terminals 6 and 7, potentiometer, cover switch, relay contact R4 | "GND" of that board. **Connected to mains** |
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
| 1 | Motor Neg | Direction relays: R1 NO and R2 NC |
| 2 | Motor Pos | Direction relays: R1 NC and R2 NO |
| 3 | AC neutral, pot switch | N |
| 4 | AC | L, through the power switch, the emergency stop (NC) and F |
| 5 | Pot switch | Start/stop button (NO), whose other side is N |
| 6 | Motor switch | Relay R4, common contact |
| 7 | Motor switch, +15 V | Cover switch, then relay R4 |
| P1 | Speed, +12 V | Potentiometer, and the optocoupler through 1 kΩ |
| P2 | Speed, wiper | Potentiometer |
| P3 | Speed, board GND | Potentiometer, and the optocoupler |

### Start

1. In the original machine, a switch in the speed potentiometer connects terminals 3 and 5, so the machine only starts from speed 0. Here the start/stop button takes the place of that switch.
2. While the button is pressed, the transformer and the rectifier get power through terminal 5.
3. The board now has its ±15 V. If the loop from 7 to 6 is closed, current flows through the coils of RL1 and RL2.
4. RL2 closes. It bridges the button, so the board stays on after the button is released. RL1 connects the motor supply to terminal 2.

This is why the firmware cannot prevent a start, and why a very short press may not start the engine: the board needs time to charge its capacitors and to pull in RL2.

> [!WARNING]
> The button no longer checks the speed setting. As drawn, the original interlock is gone, so the spindle can start at whatever speed the potentiometer is set to. Turn it down before you start.

### Stop

Whatever opens the loop from 7 to 6 switches the board off, because RL1 and RL2 drop out:

* **Relay R4** (GPIO21, `O_ENGINE_DISCHARGE`), when the controller stops the engine. The firmware calls it the discharge relay, but it does not discharge anything, it opens this loop.
* **The cover switch**, when the cover is opened. The controller gets no signal for that. It only sees that the power is gone, and logs `Engine lost power without a stop request`.
* **RL3 on the board**, when it detects an overload.

While the button is held, terminal 5 stays connected to N. RL1 is open, but the board still has power and would switch on again. For this reason the firmware keeps R4 active until the button was released.

### Contact of R4

| | Loop is on | Relay off, or controller without power | To stop the engine, the firmware must |
|:--|:--|:--|:--|
| **As built** | NC | Loop closed. The motor control board can start and stay on | switch R4 **on**, which it does |
| **Original intent**, as in the drawing | NO | Loop open. The motor control board cannot stay on | switch R4 **off**, which it does **not** do today |

The original intent is the safer design: without the controller, the engine could not run. As built, the start button works even if the controller has no power, and then only the emergency stop, the power switch and the cover switch stop the engine.

> [!CAUTION]
> **Wiring and firmware must match. Never change only one of them.** With the current firmware and the loop on NO, the engine would not stay on after a normal start. It could stay on only while the firmware tries to stop it, also when it handles an emergency stop. To use NO, the firmware has to invert GPIO21 first, and both have to be tested together with the motor disconnected.

### Emergency stop and power switch

Both are in series in the L wire to terminal 4. The emergency stop therefore cuts the supply of the motor control board directly, without the ESP32.

> [!WARNING]
> The 12 V and 5 V supplies are connected **before** the power switch and the emergency stop. This is by design, so that the display always shows the state of the machine. It also means that the ESP32 and the supplies are live whenever the lathe is plugged in. N also stays connected. Unplug the lathe before you open the box.

## Direction relays

![Direction relays](direction-relays.svg)

| Relay in the drawing | GPIO | Name in the code | Relay on the board | Contacts used |
|:--|:--|:--|:--|:--|
| R1 | 19 | `O_SPINDLE_DIRECTION_SWITCH_A` | K1 | C, NO, NC |
| R2 | 18 | `O_SPINDLE_DIRECTION_SWITCH_B` | K2 | C, NO, NC |
| R3 | 5 | `O_SPINDLE_OFF` | K3 | C, NO |
| R4 | 21 | `O_ENGINE_DISCHARGE` | K4 | C, NC, see [Contact of R4](#contact-of-r4) |

> [!NOTE]
> The photo shows that R1 to R4 in the drawing are K1 to K4 on the board. The GPIO numbers follow from what the firmware does with each relay. They **differ from the [pin map of the vendor](https://github.com/Xinyuan-LilyGO/LilyGo-T-Relay/blob/main/image/T-Relay-en.jpg)**, which has K1 to K4 on GPIO21, 19, 18 and 5. Do not wire a new, unmodified board by the K numbers in this table. Go by the GPIO number.

![Terminals of the relay board with all wires](photo-relay-board.jpg)

In the photo, the black wires at K1 and K2 come from terminal 1 and the red ones from terminal 2, as the drawing requires.

| Selector | R1 | R2 | R3 | M− | M+ |
|:--|:--|:--|:--|:--|:--|
| Forward | off | off | **on** | Terminal 2 | Terminal 1 |
| Reverse | **on** | **on** | **on** | Terminal 1 | Terminal 2 |
| Neutral | off | off | off | Terminal 2 | Disconnected |

* If only one of R1 and R2 switches, both motor wires are on the same terminal. The motor stops, and the board is not shorted.
* In forward, M+ is on the *negative* terminal 1. That is how the drawing shows it. The photo has a red wire at the common contact of K1 (M−) and a black one at K3 (M+). So by colour, red is positive in forward, and only the labels M+ and M− are the other way round.
* After a reset all relays are off. R3 disconnects the motor, but the board stays on.

**The relays must not switch under load.** The motor voltage is rectified mains, with peaks of about 170 V. The relays on the board are marked 10 A at 24 V DC. An arc at a much higher DC voltage may not go out, and can weld or burn the contacts. This is why the firmware waits until the board has no power, and why the power detection has to be reliable.

## Power detection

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
| 33 | Hall sensor | Sensor output. The sensor runs on 5 V | low | y |
| 2 | Backlight switch | Not in the drawings | high | |
| 23 | Lubrication | Not in the drawings | low | |

GPIO34, 35, 36 and 39 have no pull resistors. Their switches connect them to either GND or 3.3 V, so they float only while a contact moves or if a wire breaks.

**Light:** the second pole of the light switch connects 5 V to the wire W in one position and to Y in the other. The third wire, G, is GND.

**Supplies:** the 12 V supply powers the relay board. The 5 V supply powers the light, and the Hall sensor also runs on 5 V. The GND of both supplies is the ESP32 GND. Both supplies must be isolated from mains.

| Display | CLK | CS | DC (DS in the notes) | DIN / MOSI | BL | RST |
|:--|:--|:--|:--|:--|:--|:--|
| GPIO | 14 | 15 | 12 | 13 | 32 | 26 |
| Colour | bl | r | g | b | y | bl |

## Protective earth

The hand drawing does not show it, but the photos do: green wires run from the bar marked "PE" on the lathe, and one is screwed to the metal of the control box.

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

## Open questions

These points are not clear from the documents. Check them on the lathe before you rely on them:

- [ ] **F** in the wire to terminal 4: probably the fuse, although it is drawn like a lamp. The rating is not noted
- [ ] **Hall sensor output.** It runs on 5 V, but GPIO33 tolerates only 3.3 V. That is fine for an open collector output without a pull-up to 5 V
- [ ] **Backlight (GPIO2) and lubrication (GPIO23)** are in the firmware, but not in the drawings
- [ ] **Changes to the T-Relay board** are not documented. The different GPIO numbers of the relays may be one of them
- [ ] **Version of the motor control board.** The manual describes the second generation in a mini mill. The terminals match the lathe, but parts and values can differ
- [ ] **Board stops reacting after many fast presses**, until main power was switched off and on. The schematic does not explain it. RL3 has no contact that would hold it after an overload. Capacitors at the coils of RL1, RL2 and RL3 delay them, which could play a part. A useful test: when it happens, wait a minute with main power on. If the board then works again, it is a capacitor that has to discharge
