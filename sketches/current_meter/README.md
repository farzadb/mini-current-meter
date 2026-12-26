# Mini Current Meter: standalone firmware

Written December 22, 2026, at the end of a Claude chat. Updated later that day after testing on both boards, on December 24 for WiFi, the web page, the log and the final case, and on December 25 after a load test with WiFi on. It covers the new firmware, the boards it runs on, the case, and what's left to do.

## Where things stand

- **Firmware:** a new standalone sketch is in `sketches/current_meter`. This doc describes it as saved on December 24. It was tested on both boards on December 22, before WiFi, the web page and the log were added. Those were tested on December 24 and 25, mostly on Board 2. Each board keeps its own shunt value on its chip. See "Accuracy check" and "WiFi, web page and log check" below.
- **Boards:** there are two. Neither can charge a battery, because the charger chip (U104) is off both. Replacements are ordered.
- **Case:** the design is final. The screen, board, button, base and light tube fits were each checked on test prints. What's left is putting the final parts together.

## Next steps

1. Check the battery level when running from a battery. The short press works on both boards, and both say `USB` when plugged in.
2. Put the final case together. See "Case" below.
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
| Flash | The current sketch | The current sketch |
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

## WiFi, web page and log check

Done on December 24, 2026, with nothing connected to the input. These results are from Board 2.

| Test | Result |
|---|---|
| Hotspot, then joining the home WiFi from the web page | Works |
| Opening the web page | 0.4 s |
| Loading a log of 6.7 hours | 1 s, and every row of its CSV matched the log |
| Nearly 13 hours of logs | No missing seconds, even while the page was loading other logs |
| Short presses, restarts and unplugging | Each starts a new log and keeps the older ones |

WiFi shifts the current reading a little, probably because the radio warms the board.

| WiFi | Reading with nothing connected |
|---|---|
| Off | −0.08 mA |
| On the home network | −0.14 mA |
| On its own hotspot | −0.39 mA after a minute, and still dropping |

That doesn't matter for most loads. For currents of a few mA, turn WiFi off. The log keeps recording, so the web page can show it afterwards.

Later that night, the list of networks was added, and the live graph was changed to skip fewer seconds. Two problems were fixed as well: the radio could stay on after an upload, and a log could get a wrong date. Both boards have that version. When Board 2 was told to join a network that doesn't exist, it went back to its hotspot and had the list ready in about 3 seconds, without missing a reading.

Board 1 passed a shorter check. Its network was picked from the list on a phone, its log got the right date, and no seconds were missing. WiFi shifts its reading in the same way.

**Load test.** On December 25, Board 2 ran a 20 Ω load at 5 V for about 20 minutes, with WiFi off, then on the home network, then off again. These are the averages of the last 2 minutes of each part.

| WiFi | Current | Voltage |
|---|---|---|
| Off for 7 minutes | 245.88 mA | 4.938 V |
| On for 7 minutes | 245.84 mA | 4.939 V |
| Off for 5 minutes | 245.73 mA | 4.939 V |

WiFi made no visible difference: the current didn't come back up when it was switched off. The test leads moved the reading more, most likely through their contacts. They shifted it by up to 0.2 mA on their own, and by 0.9 mA at the last button press. The meter's own hotspot wasn't tried under load.

Board 2's zero was calibrated at the start of that test, seconds after the board was switched on. Check it again once the board has warmed up, because it could be about 0.1 mA off.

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

**Button.** It acts when you let go. After the first second, the screen shows what letting go will do.

| Hold | Action |
|---|---|
| Under 1 s | Start a new log, with mAh, Wh and the timer from zero |
| 1 to 5 s | Turn WiFi on or off |
| 5 to 10 s | Zero calibration |
| Over 10 s | Erase the zero calibration, but keep the shunt value and WiFi details |

**Zero calibration.** It averages 10 readings (about 3.4 s) with nothing connected and saves the result. It refuses and shows `NOT ZERO` if it sees more than 1 mA or 50 mV. The values are stored in NVS under `storage`, as `current_offset` and `voltage_offset`. Those are the stock firmware's names and format, so an old calibration still loads. Recalibrate anyway, because this sketch uses a different sensor range.

**Shunt value.** Each board's own value is saved in the same place, as `shunt_ohms`. A board without one uses 5 mΩ. To set it, change it under **Settings** on the web page, or send it in milliohms from the Arduino Serial Monitor, such as `4.94`. It accepts 4.5 to 5.5. Sending anything else from the Serial Monitor only replies with the value in use. Normal uploads keep it, but **Erase All Flash Before Sketch Upload** wipes it along with the zero calibration.

**Messages.** `NO ANSWER` means the sensor wasn't found at startup. `NO READING` means it stopped responding for 2 seconds. Warnings appear for over 10 A, over 35 V and a battery below 3.5 V.

**WiFi.** It's off after every restart, until the button turns it on. While it's on, the screen shows the meter's address where the battery level normally is.

| Situation | What the meter does |
|---|---|
| No WiFi details saved | Makes its own hotspot, `meter-a8` on Board 1 or `meter-b8` on Board 2. The web page is at `http://192.168.4.1`. |
| WiFi details saved | Joins that network, which has to be 2.4 GHz. The web page is at the address on the screen, or at `http://meter-a8.local` or `http://meter-b8.local`. |
| Can't join within 15 s | Goes back to its own hotspot, so the details can be corrected |

- **Names:** they end with the last byte of the board's MAC address.
- **Hotspot password:** 8 random digits, made once and kept on the chip. The screen shows it until a phone or PC joins.
- **To pick a network:** open the web page, then **WiFi**. Choose one from the list, type its password, and press **Join**. The meter switches right away, and its screen shows the new address. With an empty name, it only uses its own hotspot.
- **The list:** the meter scans once when its hotspot starts, and again when you press **Scan again**. A scan takes about 3 seconds and can interrupt the hotspot for a moment. It only finds 2.4 GHz networks.
- **Where they're saved:** in the same place as the calibration, as `wifi_name`, `wifi_password` and `hotspot_pass`. Normal uploads keep them, but **Erase All Flash Before Sketch Upload** wipes them.
- **No login:** anyone on the same network can open the web page and change the settings.

**Web page.** It's in `page.h`. It shows live readings and graphs of the saved logs, and it can download a log as CSV or start a new one. **Settings** has the time between log entries (1 to 3600 s) and the shunt value.

**Log.** The average current and voltage of every second are saved to the board's flash, whether WiFi is on or off. It holds about 2 days, and then the oldest entries make room for new ones. The board has no clock, so logs get their dates when the web page is opened, and only the logs since the last restart can get one. A request can arrive seconds or even an hour late, so the page tells the meter the time five times, and the meter goes by the latest. The log uses the flash space that the default partition scheme sets aside for files (`spiffs`).

USB serial is only used for the shunt value. The CPU runs at 80 MHz, the least that WiFi needs, to save battery.

## Decisions, and why

- **New Arduino sketch instead of changing the stock Rust firmware.** Roughly 40 % of that code is WiFi, InfluxDB upload and logging, spread through the main loop and display. It also needs the Rust ESP toolchain. Only the zero calibration was worth keeping.
- **Wide sensor range (±163.84 mV), not the fine one (±40.96 mV).** With 64 averages, TI's noise table works out to about 154 µA peak to peak on the wide range and 177 µA on the fine one. The fine range gains nothing at this speed and stops at 8.19 A.
- **No Adafruit INA228 library.** It has no call for the shunt temperature correction, and only a few registers are needed.
- **mAh and Wh in software.** The sensor's own counters would ignore the zero calibration.
- **Shunt value on the chip, not in the code.** The two boards need different values, and this way they run the same firmware.
- **Radio switched off at startup.** A restart, such as after an upload, can leave it running if the hotspot was on. Its heat made Board 2 read 0.24 mA low until this was added.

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
- **WiFi, web page and log:** still to try are a log that fills the memory (about 2 days), and the router going away and coming back.

The simulated tests were run before WiFi, the web page and the log were added. They covered steady loads, load steps, small and negative currents, over-range, battery levels, every button action at the time, restarts and a missing sensor. An hour at 123.45 mA and 5.012 V gave 123.5 mAh and 0.619 Wh. A load step showed in about 0.5 s. An 85 µA load read 0.06 to 0.09 mA. The test code isn't in this repo.

## Build and upload

**Arduino IDE:** choose **ESP32C3 Dev Module**, set **USB CDC On Boot** to **Enabled**, and pick the COM port. The version on both boards was built with ESP32 core 3.3.13, Adafruit SSD1306 2.5.18, GFX 1.12.6 and BusIO 1.17.4. Earlier builds used core 3.3.8 or GFX 2.0.1.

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
- Opening the serial port can restart the meter, which starts a new log. A script that switches on both DTR and RTS and then closes the port leaves the chip stopped until the next restart. The Arduino Serial Monitor doesn't.

## Case

- **Print file:** `hardware/current-meter-case-final.3mf` has all three parts: the front, the base and the button. It takes about 46 g of PLA and is meant to print without supports. The design is at https://claude.ai/artifact/WSyxqEt1qLJhzGp7NLZurV (private, so only its owner can open it).
- **Screws:** four countersunk M2×4 screws hold the screen. They measure 3.77 mm overall. M2×6 would come through the front.
- **Light tubes:** two clear 3 mm light pipes with a 3.3 mm head, sold as type LDT3.0. They have to be 16.75 mm long or just under, head included. A longer one hits the LED, so trim it and sand the cut end smooth. From the front, the left one is over the green LED and the right one over the red LED.
- **Tube holes:** they're drawn at 3.11 mm, the best fit in test prints. 3.15 mm could have been a little tighter, and 3.05 mm was too tight. Another printer or filament may need a different size.
- **Input marks:** plus, a triangle for ground, and minus. They match J102.

**To put it together**
1. Put the button into the front from behind.
2. Screw the screen to the front. The upper two screws are reached through the open bottom, which takes a thin driver shaft about 60 mm long.
3. Slide the board in.
4. Hook in the front edge of the base, then swing the back up until it clicks.
5. Push the light tubes in from the front.

To open it, hook a fingernail or a small flat screwdriver into the notch in the base's back edge, at the right end seen from the front. Then pull the base out.

## Code style

Keep it plain: one `.ino`, with only the web page in its own file, `page.h`. Use readable names, and add no new libraries unless they're really needed. When adding a feature, change only what that feature needs.

## References

- Stock firmware: `code/` in this repo, or https://github.com/hnz1102/mini-current-meter
- INA228 data sheet: https://www.ti.com/lit/ds/symlink/ina228.pdf
