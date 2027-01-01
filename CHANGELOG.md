# Changelog

## 0.3.1

For TankWise 0.34.0, which changed its domain from `tankwise` to `tankwise_heater`. **Not loaded on the board yet**: it compiles and passes the tests, but heating and cancelling from the ring and the Plan screen have not been seen working against TankWise 0.34.0. What was checked on the board was checked with 0.3.0 and TankWise 0.33.2.

### Changed

- The dial calls `tankwise_heater.boost`, `tankwise_heater.cancel_boost` and `tankwise_heater.get_plan`. With the old names and TankWise 0.34.0 every order from the ring ended in *Not applied* and the Plan screen showed `--`.
- **TankWise 0.34.0 or later is needed.** With an earlier TankWise stay on [0.3.0](https://github.com/horizonteroot/esphome-tankwise-dial/releases/tag/v0.3.0).
- Nothing else changes: the entities of TankWise keep their names (`sensor.tankwise_*`), so `tankwise_prefix` and what the dial reads are the same, and so are the device name, the texts, the hardware and the printed parts.
- Tests: no action of the old domain is left in the firmware, the README, the docs or the code.

### When updating

1. Update TankWise to 0.34.0 first, following [its guide for the domain change](https://github.com/horizonteroot/ha-tankwise/blob/main/docs/domain-change.md). Until step 2 is done the dial shows everything, but it cannot heat, cancel or show the plan.
2. Then copy `packages/tankwise.yaml`, `dial/twd_plan.h` and `tankwise-dial.yaml` again (or the whole folder) and install the firmware on the dial.
3. No substitution changes. A `tankwise_entry_id` set for the old TankWise still reaches the recovered water heater.
4. *Allow the device to perform Home Assistant actions* is still needed.
5. After the update over WiFi, leave the dial powered for more than a minute (two is better) before unplugging it.

## 0.3.0

The first version that runs on the real device. Checked on the board, with ESPHome 2026.12.3 and TankWise 0.33.2: start-up with the logo, the picture and its colours, the picture turned 180°, the ring, the push button, the touch screen, the LEDs, the connection with Home Assistant, the plan, changing the liters of the appointment, heating from the ring, updates over WiFi and the tank probe (type T thermocouple with a MAX31856). **Not checked yet:** cancelling a heating and changing the mode from the screen, the Night screen, the frame rate, reconnections, the two DS18B20 probes and running for weeks.

### Added

- `display_rotation` (`0`): turns the picture `0`, `90`, `180` or `270` degrees. A touch anywhere is a press, so the touch needs no turning.
- `led_off_delay` (`never`): with a duration (`0s`, `30s`, `3min`, `1h`) the LEDs turn off that long after the screen does, also while heating or with hot water running, and come back when the screen turns on. They fade out in about 2 seconds and come back in half a second. The **LED lights** switch still has the last word, and a restart counts as the screen just turned on. With `never` nothing changes.
- [hardware/](hardware/README.md): a printed mount that puts the display in the place of the thermostat knob of one model of water heater (Edesa TRE 100), and a drilling template for the cable. It needs a hole in the front panel of the water heater: read its warnings first.
- `dial/twd_plan.h`, shared with esphome-tankwise-knob: reads the plan from the answer of Home Assistant.
- Tests: the plan from the response template to what the firmware reads, with the real ArduinoJson (the wrapped answer read whole, an answer without `response` keeps the plan there was, a null is never a zero); `led_off_delay` (nothing changes with `never`, lit at 2:59 and dark shortly after 3:00, back with the screen, the switch both ways, `0s`, the 32-bit clock going round); no night with `night_start` equal to `night_end`; every template switch states its `restore_mode`; the printed parts are there, open and carry no text in another language.

### Changed

- The README, the header of `tankwise-dial.yaml`, [docs/wiring.md](docs/wiring.md) and [docs/hardware-checklist.md](docs/hardware-checklist.md) say what has been checked on the board and what has not.
- The LEDs no longer stay lit with the screen off in every case: that is the default, and `led_off_delay` changes it.
- The README says that the board is connected with the USB cable that comes in the box (there is no USB-C socket in sight), that TankWise 0.33.2 is the version tested, and that the "do not open it" warnings have one exception, the optional printed mount.
- [docs/wiring.md](docs/wiring.md): a flat cable with its contacts on opposite sides reverses the numbering on the breakout (pin n comes out on 13 - n), and the warning to measure 5 V and GND before connecting anything is stronger.
- [docs/shared-code.md](docs/shared-code.md) no longer links to esphome-tankwise-knob, which is not published yet.
- The workflow also compiles with `display_rotation: "180"` and `led_off_delay: 3min`.

### Fixed

- **The touch screen did not start** (`touchscreen is marked FAILED: Failed to read chip ID` in the log). The display turns on the supply of the touch controller, and the I2C bus was set up before the display. Now the bus (`setup_priority: 500`) and the touch screen (`setup_priority: 450`) are set up after it, and a controller that does not answer the first time is not given up as failed (`skip_probe: true`). The three settings were added together; which of them is the one that matters was not worked out.
- **The screen stayed black at start-up until a press.** The **Display** switch did not state a `restore_mode`, so ESPHome used `ALWAYS_OFF` and ran its turn-off action during start-up, which put the screen to sleep before the logo. It is now `restore_mode: DISABLED`.
- **The plan was always empty**: the Plan screen showed `--` and Rest never showed the next heating, with nothing in the log. Home Assistant sends the answer of the response template as `{"response": ...}` and the firmware read it one level too high, got zeros and empty lists, and took that for a valid plan. Now it reads inside `response`; an answer that is not what it expects writes `Plan not received: unexpected answer` in the log and leaves the plan there was.
- The response template no longer ends in `| tojson`: with it, a value TankWise had not worked out was written as `null`, Home Assistant could not turn the text into an object, and the whole plan arrived as a text.
- A cost or an expected temperature that is not known shows as `--`, not as `0`.

### When updating

- Copy the whole folder again: there is a new file, `dial/twd_plan.h`, and `tankwise-dial.yaml` includes it. If you keep your own copy of `tankwise-dial.yaml`, add the two new substitutions (`display_rotation: "0"` and `led_off_delay: never`) and the line `- dial/twd_plan.h` under `includes`.
- Nothing has to be changed in Home Assistant. *Allow the device to perform Home Assistant actions* is still needed for the plan.
- The defaults leave everything as it was. With the printed mount, set `display_rotation: "180"`.
- After the update over WiFi, leave the dial powered for more than a minute (two is better) before unplugging it. ESPHome otherwise takes the update as failed and goes back to the previous version by itself.

## 0.2.0

Still **not tested on the real device**.

- The 5 LEDs now show what the water heater is doing instead of the colour of the screen, and they stay lit while the screen is off:
  - **Hot water running** (with a hot water meter): blue, one blink per second. It wins over the rest.
  - **Heating:** orange-red, or yellow when only solar surplus is used. The blinks follow the power: one per second at the full power TankWise has learned, and never slower than one every 5 seconds. Without a power reading, one per second.
  - **Not heating:** steady, from blue at `led_cold_temperature` (38 °C) or less, through green, to orange-red at the cut-off temperature.
  - **Without data** from TankWise: off.
- A blink is a smooth rise and fall of the brightness, and changes of state fade. The LEDs have their own clock, some 60 steps per second, whatever `animation_fps` is.
- New switch **LED lights**: on the first time, and after a restart as it was left. Off also silences the feedback flashes.
- New substitutions `led_cold_temperature` and `led_water_end_delay`.
- The logic is in `dial/twd_leds.h`, which only this board has. The files shared with esphome-tankwise-knob did not change.
- Tests: colours, speeds, priorities, the end of the water, a meter that restarts or goes missing, reconnection, the switch in every state, the screen off and every change of state without a jump.

## 0.1.2

Still **not tested on the real device**.

- Without a screen there are no orders: when LVGL or the display driver did not start, or there was no memory for the picture, the ring, the touch and the push button are ignored and nothing is sent to TankWise. Whatever was being chosen, counted down or waiting to be sent is dropped. WiFi, the API, the sensors, the probes and updates over WiFi keep working. A screen that is off after its time-out is not a failure: the first gesture turns it on, as before.
- New diagnostic binary sensor **Display problem**, enabled by default, and one error line in the log.
- What cannot be detected is in the README: the screen is only written to, so a loose cable, a dead panel or a dead backlight look the same as a working screen.
- `dev/screenshots.py` runs the preview tour itself after deleting its own pictures of that language, and writes nothing if any of the 14 is missing. It could silently reuse pictures from an earlier run.
- Tests: with a failed screen, turning, touching and pressing never send anything; with a working one nothing changes.

## 0.1.1

Still **not tested on the real device**.

- Fixed: leaving the Appointment or the Mode screen without turning the ring sent back the value read when the screen was opened, and silently undid a change made in Home Assistant in the meantime. Now the screen follows TankWise until the ring is turned, and only a value chosen on the dial is ever sent.
- Fixed: the Appointment screen stayed on `--` when the value arrived after the screen was opened.
- `dial/twd_core.h`, `dial/twd_render.h` and `dial/twd_esphome.h` are now the same files as in esphome-tankwise-knob, byte for byte, and so are `packages/appointment.yaml` and `packages/water_meter.yaml`. What only the knob has (vibration, a bottom temperature from an entity, the last reading on the Offline screen) is off here. See [docs/shared-code.md](docs/shared-code.md); `dev/compare-shared.sh` compares the two repositories.
- The picture is redrawn in smaller pieces (only the part of a ring that changed), which sends fewer pixels to the screen per frame. The 14 screens look the same: compared with 0.1.0 pixel by pixel, the only differences are in the smoothing of edges (the numbers are in docs/shared-code.md).
- Tests: a value changed outside while its screen is open, an appointment that arrives late, the picture redrawn in pieces against the picture drawn whole, and the knob-only options staying off.

## 0.1.0

First version. **Not tested on the real device yet**: it compiles, its behaviour is covered by unit tests and the screens were checked in the desktop preview only.

- ESPHome configuration for the Elecrow CrowPanel 1.28" Rotary Display (ESP32-S3), split into packages and driven by a substitutions block.
- 14 screens: start-up, rest, turn, release, heating, solar, shower, plan, appointment, probes, mode, warning, offline and night, with an animated water background and the light ring following each screen.
- Orders to TankWise (heat now, cancel, mode, appointment liters), each one confirmed against TankWise within 5 seconds. Nothing is sent or stored while offline.
- Screen time-out with a `Display` switch in Home Assistant.
- English and Spanish, chosen at build time.
- Optional probes: MAX31856 thermocouple and two DS18B20.
- Desktop preview with simulated data (ESPHome host platform and SDL).
- Unit tests, language and text-fit tests, and a workflow that compiles the four combinations of language and probes.
