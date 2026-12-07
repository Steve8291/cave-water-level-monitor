# TFmini Plus 5V High-Side Power Switch Wiring Guide (Through-Hole)

This circuit lets ESP32 `GPIO 25` (`LIDAR_5V_CTRL_PIN`) switch the TFmini Plus `+5V` supply on the **high side** using all **through-hole** parts, matching `LIDAR_5V_ON = HIGH` and `LIDAR_5V_OFF = LOW` in firmware.

## Why High-Side Switching Is Used
* **Prevents UART back-powering:** Cutting `+5V` rather than `GND` prevents the TFmini Plus from leaking current through its UART `TX`/`RX` lines during deep sleep.
* **Clean 5V gate drive from 3.3V logic:** `Q1` (`2N2222A` NPN) translates `GPIO 25`'s `3.3V` signal so `Q2`'s gate swings fully between `+5V` (completely OFF) and `0V` (fully ON).

## Through-Hole Parts List
| Ref | Part | Package | Specs / Notes |
| :--- | :--- | :--- | :--- |
| **Q1** | `2N2222A` (or `2N3904`) | **TO-92** (Through-Hole) | NPN driver transistor (`E-B-C` pinout left-to-right) |
| **Q2** | `NDP6020P` or `FQP27P06` | **TO-220** (Through-Hole) | Logic-level P-channel MOSFET (`G-D-S` pinout left-to-right) |
| **R1** | `1 kΩ` resistor | Axial 1/4 W | Limits ESP32 `GPIO 25` base current (~2.6 mA) |
| **R2** | `10 kΩ` resistor | Axial 1/4 W | Pulls Q2 Gate to `+5V` so sensor stays OFF during boot/deep sleep |
| **C1** | `10 µF – 47 µF` capacitor (optional) | Radial Electrolytic (`≥10 V`) | Smooths TFmini Plus IR LED current pulses on the switched `+5V` rail |

## Pinout Reference (Front Facing You, Leads Down)
* **`2N2222A` (`TO-92`):** Pin 1 = **Emitter**, Pin 2 = **Base**, Pin 3 = **Collector**
* **`NDP6020P` / `FQP27P06` (`TO-220`):** Pin 1 = **Gate**, Pin 2 = **Drain** (also connected to metal tab), Pin 3 = **Source**

## Schematic Diagram

```text
                      +5V Supply
                          │
           ┌──────────────┴──────────────┐
           │                             │
          [R2] 10kΩ                     (S) Source (Pin 3)
           │                             │
           ├────────────────────────────(G) Gate (Pin 1)   Q2: NDP6020P / FQP27P06
           │                             │                 (TO-220 P-Channel MOSFET)
          (C) Collector (Pin 3)         (D) Drain (Pin 2)
           │                             │
GPIO 25 ──[R1] 1kΩ ──(B) Base (Pin 2)    ├───► TFmini Plus +5V (Red)
                      │  Q1: 2N2222A     │
                     (E) Emitter (Pin 1) [C1] 10µF–47µF (optional, + to +5V)
                      │                  │
                     GND ────────────────┴───► TFmini Plus GND (Black)