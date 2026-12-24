# QW Hawk v1.0 · Wiring reference

[Overview](../README.md) · [Hardware manual](QW-Hawk-v1.0-Hardware-Manual.pdf) · [Pin map](../hardware/Pad-map.csv) · [All 48 stacking contacts](../hardware/Stack.csv)

Read each board from its component side. On PCB1 put USB-C at the bottom. On PCB2 put the input holes at the top. Match the rear connectors by pin number before applying power. A reference designator such as U2 identifies a different component on each board.

## Flight controller · PCB1

![PCB1 component-side placement and connector map](images/Hawk-Flight-Controller.png)

The USB-C port talks to the **GD32 probe**. The H7 can be halted, inspected and programmed through the SWD bridge once the probe works. The H7 also has a separate serial path to a companion computer.

| Header | Pins in numerical order | Notes |
| --- | --- | --- |
| H1 | +3.3, BOOT0, GND | 2–3 holds H7 BOOT0 low. SW1 resets the H7 |
| H2 | Signal, 5V_CORE, GND | PPM reaches PF9 through U10. PA4 reports core power |
| H4–H11 | GND, signal | M1–M8 use PA8, PA9, PA10, PA11, PB4, PB5, PB0, PB1 |
| H12 | GND, PD5 TX, PD6 RX, unassigned | USART2 for a separately powered companion |
| H13 and H14 | +3.3, GND, PH7 SCL, PH8 SDA | Same I²C3 bus on both headers |
| H15 and H16 | Rear 2 × 12 headers | Mate to PCB2 H1 and H2 respectively, pin for pin |
| H17 | GND, CANL, CANH | TCAN332G. Provide termination at the two physical bus ends |

Use external ESCs for motor power. TX and RX are named from the H7. Check module logic levels before wiring. USB power alone does not feed the receiver’s 5V_CORE pin.

### Sensor and logging pins

| Device | Bus pins | Control pins |
| --- | --- | --- |
| U5 IMU | PA5 SCK, PA6 MISO, PA7 MOSI | PE8 select, PE3 interrupt |
| U8 IMU | PE2 SCK, PE5 MISO, PE6 MOSI | PE9 select, PE4 interrupt |
| U6 pressure | PB8 SCL, PB9 SDA | PG0 interrupt |
| U9 pressure | PF1 SCL, PF0 SDA | PG1 interrupt |
| U7 compass | PF14 SCL, PF15 SDA | Poll for new samples |
| CARD1 | PC8–PC11 DAT0–DAT3, PC12 clock, PD2 command | PG12 is high with a card seated. See the switch test below |

**Card detection.** Pads 11 and 12 are both SW on the [SOFNG TF-001B](https://datasheet.lcsc.com/lcsc/2009111836_SOFNG-TF-001B_C125617.pdf#page=2). They share `SD_C` and `PG12`. With no card, SW closes to ground. Insertion opens the contact and the 10 kΩ R30 pulls PG12 high. Configure that GPIO as an input without an internal pull. LED1 shows physical presence. Check that the firmware can mount and read the card separately.

## Power and I/O · PCB2

![PCB2 component-side power converters, input shunt and I/O headers](images/Hawk-Power-Board.png)

The positive input passes through R1 before reaching five parallel buck converters. Four enable lines are active low. LED4–LED7 indicate the commands. Measure the outputs to confirm regulation.

| Rail | Control | Connections on PCB2 |
| --- | --- | --- |
| 5V_CORE | U6 always enabled with adequate input | H1 to the flight board |
| 12V_AUX | PI4 low | H3 odd pins positive, even pins ground. H11 ground then positive |
| 5V_SERVO | PI5 low | H7, H6, H5, H4 carry channels 1–4 in that order |
| 5V_SONAR | PI6 low | H12 front, H13 left, H14 down, H15 right |
| 5V_NAV | PI7 low | H8 USART3, H9 USART6, H10 UART8 |

Serial header order is **5 V, GND, TX, RX** with 3.3 V logic. Servo headers use signal, 5 V, ground. Sonar headers use ground, 5 V, trigger, echo. The shunt measures only current flowing through R1. An ESC branch wired directly to the battery is outside that measurement.

> [!WARNING]
> Inspect each of the five diode bands before powering PCB2. Treat all outputs as potentially live at startup. The `+25.0_IN` net name does not establish a battery or current rating. Use current-limited bench power with loads disconnected. See manual pages 10–15.

## Diode and card checks

[![D1–D5 striping and R30 card detection measurement points](images/QW-Hawk-Bench-Checks.png)](QW-Hawk-Circuit-Review.pdf)

- **PCB2 D1–D5** · The [SS34-MS](https://datasheet.lcsc.com/lcsc/2202131930_MSKSEMI-SS34-MS_C2836396.pdf#page=1) band identifies the cathode. It goes on pad 1 at converter pin 2 and the corresponding inductor pad 1. Pad 2 is the grounded anode. The stored pin names are reversed, while the drawing, pad connections and STEP stripes agree. Preserve the pad numbers and routing.
- **PCB1 CARD1** · With PCB1 powered by USB alone, measure R30 pad 2 against TP5. Expect about 0 V empty and 3.3 V seated. Card pin 2 is PC11 (DAT3). Keep both SW tabs together on PG12. A substituted socket needs its own contact check.

[Four-page circuit review](QW-Hawk-Circuit-Review.pdf) · [Diode schematic](images/Hawk-Diode-Schematic.png) · [Card schematic](images/Hawk-Card-Schematic.png) · [Meter points](images/Hawk-Card-Check.png)

## Program the onboard probe

The [flashing procedure](QW-Hawk-Hybridlink-Flashing-Guide.pdf) uses a **working older Hawk H7 probe** with the P2 bridge in the [Rev 0.1A schematic](https://github.com/QuayeWorks/Hawk-H7/blob/main/Schematic_QuayeWorks-Hawk-H7_2025-04-20.png). Confirm the wiring by continuity before connecting the two boards. The helper will halt the connected target.

![SWD wiring from the older Hawk P2 bridge to the new Hawk U2](images/Hawk-Programming.png)

1. Disconnect propulsion, power boards and USB. Remove the shunts from donor P2 and new P1.
2. Connect donor P2.16 to new TP5 first, P2.8 to TP1 and P2.10 to TP2. Leave supply and reset pins disconnected.
3. Power the new board through a current-limited USB power-only lead. Confirm 3.3 V from TP3 to TP5. Connect only the old probe to computer USB data.
4. With Python 3.9+ and OpenOCD 0.12.0 available, open PowerShell at the extracted repository root. Check the image and create a private full-flash backup.

```powershell
py -3 .\tools\hawk.py check
py -3 .\tools\hawk.py probe
```

5. Confirm the **GD32F103CBT6** top marking, Cortex-M3, 128 KiB flash, 20 KiB RAM and stable UID. Keep the first backup. If every check passes and the existing probe contents can be replaced, follow the confirmation prompt.

```powershell
py -3 .\tools\hawk.py install
```

6. Wait for `INSTALL VERIFIED`. Power off both boards and remove the leads, ground last. With P1 open, connect only the new board by USB data. Expect `0483:3752` plus a serial port.
7. With power removed, fit P1 7–8 and 9–10. Reconnect USB and run `py -3 .\tools\hawk.py h7`. This checks and halts the H7 without programming it. Power-cycle afterward.

<details>
<summary>Enlarge the new U2 test pads and check the bridge settings</summary>

![GD32 programming pads immediately right of U2](images/Hawk-SWD-Pads.png)

TP1 and TP2 program U2. TP6 and TP8 are the probe’s outgoing signals to the H7. They serve different ends of the connection.

| PCB1 P1 pair | Function |
| --- | --- |
| 3–4 and 5–6 | Probe serial TX to H7 PB15, H7 PB14 back to probe RX |
| 7–8 and 9–10 | SWDIO and SWCLK to the H7 |
| 11–12 | Optional SWO trace |
| 13–14 | Optional H7 reset |
| 1–2 and 15–16 | Shared supply and ground respectively. No shunts needed |

</details>

## Additional references

- [Component list](../hardware/Components.csv) and [hole positions](../hardware/Holes.csv)
- [STEP placement comparison](../hardware/STEP-placements.csv) and [rendering notes](Render-notes.md)
- [Debug probe build and licenses](../firmware/BUILD.md) and [flight processor bench project](../firmware/h7/README.md)
