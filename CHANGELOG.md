# Changelog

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
