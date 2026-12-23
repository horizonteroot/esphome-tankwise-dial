# Changelog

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
