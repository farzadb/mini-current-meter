# Mini Current Meter: handoff

Written December 22, 2026, at the end of a Claude chat, and updated later that day after testing on both boards. It covers the new firmware, the boards it runs on, and what's left to do.

## Where things stand

- **Firmware:** a new standalone sketch is in `sketches/current_meter/current_meter.ino`. It runs on both boards, and each board keeps its own shunt value on its chip. See "Accuracy check" below.
- **Boards:** there are two. Neither can charge a battery, because the charger chip (U104) is off both. Replacements are ordered.
- **Case:** the full 3D-printed case is printing. The screen fit and the front were already checked on a test print.

## Next steps

1. Check the battery level when running from a battery. The short press works on both boards, and both say `USB` when plugged in.
2. Fit the board into the new case.
3. When the charger chips arrive, finish the boards. See "Boards" below.

## Hardware

| Signal | Where | Notes |
|---|---|---|
| I2C SDA, SCL | GPIO 8, GPIO 7 | 10 kΩ pull-ups on the board |
| INA228 sensor | I2C 0x40 | Shunt R308 is a 5 mΩ part. Each board's measured value is saved on its chip. ALERT goes to GPIO 10 and isn't used. |
| SSD1306 screen | I2C 0x3C | 128 × 64. Pin order is GND, VCC, SCL, SDA. |
| Button | GPIO 9 | Low when pressed. It's also the BOOT pin, so holding it at power-on starts download mode. |
| Supply voltage | GPIO 3 | Reads half of the supply after the power switch: the battery, or roughly 4.6 to 4.9 V on USB. |
| Input J102 | Left to right from the front: IN+, GND, IN− | Current reads positive when it flows from IN+ to IN−. Voltage is measured at IN+. |

The module is an ESP32-C3-WROOM-02-N4 (4 MB flash, native USB).

**Limits**
- Never reverse IN+ and GND. The README says it destroys the INA228.
- The README allows 35 V and 10 A. The input uses 2.54 mm header pins, which are commonly rated around 3 A each, so treat 3 A as the practical limit.

## Boards

| | Board 1 | Board 2 |
|---|---|---|
| State | Runs from USB, 3.3 V is good | Runs from USB |
| Charger U104 | Killed by a reversed battery, then removed | Removed months ago, probably the same fault |
| Flash | The latest sketch | The latest sketch |
| Shunt value saved on the chip | 4.94 mΩ | 4.99 mΩ |
| Port last seen | COM12 | COM13 |
| MAC address ends in | A8 | B8 |

- The replacement is an **MCP73831T-2ACI/OT** (4.2 V, SOT-23-5). Don't use the MCP73832, because it can't drive the green LED.
- Check polarity with a meter before connecting any battery. On J103, pin 1 is GND and pin 2 is battery +. The battery that did the damage has its plug wired backwards for this board, and U104 has no reverse protection.
- Both boards should still run from USB or a battery without U104. They just can't charge.

## Accuracy check

Done on December 22, 2026, against a Fluke 115 multimeter and the display of a Hanmatek HM305 bench supply. Each board's shunt is slightly off, so each needs its own value: 4.94 mΩ on Board 1 and 4.99 mΩ on Board 2.

| Board | Test | Shunt value used | Meter | Fluke 115 | Supply |
|---|---|---|---|---|---|
| 1 | 10 Ω at 5 V | 5 mΩ | 427.70 mA | 434 mA | 435 mA |
| 1 | 5 Ω at 5 V | 5 mΩ | 833.90 mA | 841 mA | 839 mA |
| 1 | 1 Ω with a 1.5 A limit | 5 mΩ | 1476.66 mA | 1496 mA | 1500 mA |
| 1 | 1 Ω with a 1.5 A limit | 4.94 mΩ | 1494.55 mA | 1496 mA | 1500 mA |
| 2 | 1 Ω with a 1.5 A limit | 4.94 mΩ | 1511.90 mA | 1496 mA | 1500 mA |
| 2 | 1 Ω with a 1.5 A limit | 4.99 mΩ | Correct, number not noted | Not noted | Not noted |

With no load, the voltage matched the Fluke on both boards. On Board 1, both showed 4.992 V. With the supply off, Board 1 read 0.02 mA and −0.3 mV.

- The Fluke is rated at about ±1 % on DC amps, so these tests can't prove the meter is any better than that.
- Board 1's value is the best fit for all three loads. Board 2's comes from the 1.5 A test alone.
- Under load, the meter shows less than the supply's own display. The test leads between them acted like 0.5 to 0.7 Ω, and the meter is right about the voltage at its input.

**To check a board**
1. Calibrate the zero with nothing connected.
2. Wire one loop: supply + to IN+, IN− to the multimeter's A jack, its COM jack to a 1 Ω load (5 W or more), and the load to supply −. Join GND to supply − as well.
3. Set 5 V and a 1.5 A limit, so the supply holds the current steady. It lowers its voltage to do that, so about 2 V on the meter is normal. Compare the current readings. To correct the meter, multiply its shunt value by the meter's reading, divide by the multimeter's, and send it the result. See "Shunt value" below.
4. For voltage, take the multimeter out of the loop so no current flows, then measure across IN+ and GND with the red lead in the V jack.

## How the firmware works

**Sensor.** The sketch talks to the INA228 directly, without a sensor library. A new reading arrives every 0.34 s.

| Register | Value | Meaning |
|---|---|---|
| CONFIG 0x00 | 0x0020 | ±163.84 mV range, shunt temperature correction on |
| ADC_CONFIG 0x01 | 0xFBD3 | Current 4120 µs, voltage 1052 µs, temperature 150 µs, 64 averages |
| SHUNT_CAL 0x02 | 4096 | 312.5 nV per step across the shunt, which is 62.5 µA with 5 mΩ |
| SHUNT_TEMPCO 0x03 | 50 | ppm/°C, same as the stock firmware |

**Display values.** Up to 8 readings are averaged while they hold steady. The average restarts when a reading jumps by more than 0.3 mA + 0.2 %, or 5 mV + 0.1 %. Units change to A, V or W at 2, and back to milli-units below 1.5.

**mAh and Wh.** These are added up in the sketch from every zero-corrected reading, not from the averaged ones. They're lost at power-off.

**Button**

| Hold | Action |
|---|---|
| Under 1 s | Restart mAh, Wh and the timer |
| 1 to 5 s | Nothing, just shows a countdown |
| 5 to 10 s | Zero calibration |
| Over 10 s | Erase the zero calibration, but keep the shunt value |

**Zero calibration.** It averages 10 readings (about 3.4 s) with nothing connected and saves the result. It refuses and shows `NOT ZERO` if it sees more than 1 mA or 50 mV. The values are stored in NVS under `storage`, as `current_offset` and `voltage_offset`. Those are the stock firmware's names and format, so an old calibration still loads. Recalibrate anyway, because this sketch uses a different sensor range.

**Shunt value.** Each board's own value is saved in the same place, as `shunt_ohms`. A board without one uses 5 mΩ. To set it, send the value in milliohms from the Arduino Serial Monitor, such as `4.94`. It accepts 4.5 to 5.5. Sending anything else only replies with the value in use. Normal uploads keep it, but **Erase All Flash Before Sketch Upload** wipes it along with the zero calibration.

**Messages.** `NO ANSWER` means the sensor wasn't found at startup. `NO READING` means it stopped responding for 2 seconds. Warnings appear for over 10 A, over 35 V and a battery below 3.5 V.

There's no WiFi, and USB serial is only used for the shunt value. The CPU runs at 80 MHz to save battery.

## Decisions, and why

- **New Arduino sketch instead of changing the stock Rust firmware.** Roughly 40 % of that code is WiFi, InfluxDB upload and logging, spread through the main loop and display. It also needs the Rust ESP toolchain. Only the zero calibration was worth keeping.
- **Wide sensor range (±163.84 mV), not the fine one (±40.96 mV).** With 64 averages, TI's noise table works out to about 154 µA peak to peak on the wide range and 177 µA on the fine one. The fine range gains nothing at this speed and stops at 8.19 A.
- **No Adafruit INA228 library.** It has no call for the shunt temperature correction, and only a few registers are needed.
- **mAh and Wh in software.** The sensor's own counters would ignore the zero calibration.
- **Shunt value on the chip, not in the code.** The two boards need different values, and this way they run the same firmware.

**Stock firmware problems that shouldn't come back**
- It averages for about 3.2 s per reading, so its 300 calibration samples are really one or two readings.
- It reads current in 78 µA steps and tops out at 8.19 A, though the README says 10 A.
- Its calibration corrects volts and amps, but not watts.
- Without WiFi it still waits about 10 s for internet time at startup.

## Not proven yet

- **Noise:** the simulation used TI's figures. If small currents stick at multiples of 0.06 mA on the real board, try the fine range. In `startSensor()`, write 0x0030 to CONFIG and multiply the SHUNT_CAL formula by 4, so it stays 4096. Set `SHUNT_VOLTS_PER_STEP` to `78.125e-9` (about 15.6 µA per step). The limit is then about 8.2 A.
- **Open input:** calibration worked on Board 1. If Board 2 shows `NOT ZERO` with nothing connected, it may be picking up hum. Joining IN+ to GND should settle it.
- **Battery level:** the 3.55 to 4.05 V scale for 0 to 100 % hasn't been tried with a battery. It comes from the schematic and the stock code, like the 4.35 V level for `USB`, which does work.
- **10-second erase:** it should clear the zero calibration and keep the shunt value. That hasn't been tried on a board since the shunt value moved to the chip.

The simulated tests covered steady loads, load steps, small and negative currents, over-range, battery levels, every button action, restarts and a missing sensor. An hour at 123.45 mA and 5.012 V gave 123.5 mAh and 0.619 Wh. A load step showed in about 0.5 s. An 85 µA load read 0.06 to 0.09 mA. The test code isn't in this repo.

## Build and upload

**Arduino IDE:** choose **ESP32C3 Dev Module**, set **USB CDC On Boot** to **Enabled**, and pick the COM port. The versions on both boards were built with ESP32 core 3.3.8, Adafruit SSD1306 2.5.18, GFX 1.12.6 and BusIO 1.17.4. An earlier build used core 3.3.13 and GFX 2.0.1.

**Command line (PowerShell, from the repo root):** the IDE includes `arduino-cli`. On this PC the IDE is in `%LOCALAPPDATA%\Programs\Arduino IDE`. It can also be in `C:\Program Files\Arduino IDE`.

```powershell
$cli  = "$env:LOCALAPPDATA\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
$conf = "$env:USERPROFILE\.arduinoIDE\arduino-cli.yaml"
$fqbn = "esp32:esp32:esp32c3:CDCOnBoot=cdc"

& $cli board list --config-file $conf
& $cli compile --config-file $conf --fqbn $fqbn sketches\current_meter
& $cli upload --config-file $conf --fqbn $fqbn -p COM13 sketches\current_meter
```

Close the Serial Monitor first, since it holds the port. Use the port that `board list` shows.

**Known traps**
- Use `Wire.begin(8, 7)`, with SDA first. `Wire.begin(12, 11)` uses the flash chip's pins and causes a boot loop (`TG1WDT_SYS_RST`).
- If a sketch prints nothing to the Serial Monitor, set **USB CDC On Boot** to **Enabled** and upload again.

## Case

- The print file is `current-meter-case-v3.3mf`, sent in the chat. The design is at https://claude.ai/artifact/WSyxqEt1qLJhzGp7NLZurV (private, so only its owner can open it).
- Four countersunk M2×4 screws hold the screen. They measure 3.77 mm overall. M2×6 would come through the front.
- Screw the screen to the front first, then slide the board in. The upper two screws are reached through the open bottom, which takes a thin driver shaft about 60 mm long.
- The marks under the input are plus, a triangle for ground, and minus. They match J102.

## Code style

Keep it plain: one `.ino`, readable names, no new libraries unless they're really needed. When adding a feature, change only what that feature needs.

## References

- Stock firmware: `code/` in this repo, or https://github.com/hnz1102/mini-current-meter
- INA228 data sheet: https://www.ti.com/lit/ds/symlink/ina228.pdf
