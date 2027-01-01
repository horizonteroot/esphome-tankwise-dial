# esphome-tankwise-dial

**A round display with a rotary ring for a water heater managed by [TankWise](https://github.com/horizonteroot/ha-tankwise), built with ESPHome.**

It shows the hot water that is left as showers, what TankWise is doing and what it plans to do, and lets you ask for more hot water by turning the ring. It runs on an Elecrow CrowPanel 1.28" Rotary Display (ESP32-S3).

![The 14 screens](docs/images/screens.png)

*The screens above come from the desktop preview in [dev/](dev/), not from a photo of the device.*

---

## Status: running on the real device, not all of it checked

Version 0.3.0 of the firmware runs on a CrowPanel 1.28" with ESPHome 2026.12.3, Home Assistant and TankWise 0.33.2. Everything below was checked with that version.

**Version 0.3.1 has not been loaded on the board yet.** It differs from 0.3.0 in one thing: it calls the actions of TankWise 0.34.0, which changed its domain to `tankwise_heater` (`tankwise_heater.boost`, `tankwise_heater.cancel_boost` and `tankwise_heater.get_plan`). It compiles and passes the tests; heating and cancelling from the ring and the Plan screen have not been seen working against TankWise 0.34.0.

**Checked on the board:**

- Start-up with the logo, the picture and its colours, and the picture turned 180°.
- The ring, the push button and the touch screen.
- The LEDs.
- The connection with Home Assistant and the Plan screen.
- Changing the liters of the appointment and heating from the ring.
- Updates over WiFi.
- The tank probe: a type T thermocouple with a MAX31856 on the 12-pin connector.

**Not checked yet:**

- Cancelling a heating from the screen.
- Changing the mode from the screen.
- The Night screen.
- The frame rate.
- Reconnections (WiFi or Home Assistant going away and coming back).
- The two DS18B20 probes.
- Running for weeks.

The behaviour (what each turn and press does, what is sent to TankWise and when) is also covered by unit tests that run on a computer, and the firmware is compiled in every push. The full list to go through on your own unit is in [docs/hardware-checklist.md](docs/hardware-checklist.md). Expect to adjust a few substitutions the first time.

## ⚠️ Safety first

- A water heater works at **230 V mains voltage** and holds water hot enough to scald. **Do not open it** and **do not touch its thermostat, its thermal cut-out or its safety valve.**
- The dial **does not replace** any of those protections. It only sends orders to TankWise, the same ones you can send from Home Assistant. It never switches the heater itself.
- The optional probes go in the thermowell and on the outside of the pipes. Nothing in this project needs the heater's electrical cover to be removed.
- **The only exception** to the two points above is the optional printed mount, which needs a hole drilled in the front panel of the water heater. That is work for a qualified electrician and has its own warnings: read [hardware/README.md](hardware/README.md) first. Nobody has to use it: the dial works the same on a table or on a wall.
- This project is provided as-is, without any warranty. You are responsible for your own installation.

---

## What it does

- **Showers left**, in big digits, over a water background whose level is the hot water you have.
- **Heat now:** turn the ring to pick a temperature, let go, and after a 3-second countdown TankWise heats to it. Press during the countdown and nothing is sent.
- **What is happening:** heating from the grid, heating with solar surplus (and how many watts), a shower in progress (liters used, with a hot water meter), or a warning when the plan will not cover an appointment.
- **The plan for the next 24 hours** around the edge of the screen: grid heatings with their cost, the solar window and your appointments.
- **Appointment liters and TankWise mode**, changed with the ring.
- **The three temperatures** (outlet, bottom of the tank, cold inlet), from TankWise or from probes wired to the dial.
- **What the water heater is doing at a glance**, with the 5 LEDs, also while the screen is off (or not, if you would rather have them dark: `led_off_delay`). See [The LEDs](#the-leds).
- **English or Spanish**, chosen when you install it.

Every order is checked: if TankWise does not confirm it within 5 seconds, the dial goes back to the real state and shows *Not applied*. Without connection no order is sent or stored, so nothing happens later by surprise. A value that is missing shows as `--`, never as a zero or as an old reading.

## Parts

| Part | Required | Notes |
|---|---|---|
| Elecrow CrowPanel 1.28" HMI ESP32 Rotary Display | Yes | ESP32-S3, 240x240 round touch screen, rotary ring with push button, 5 RGB LEDs |
| The USB cable that comes in the box, and a 5 V supply | Yes | The board has no USB-C socket in sight: it is connected with the cable supplied with it. The first install goes over USB |
| MAX31856 board and a thermocouple (type T by default) | No | Tank temperature, in the thermowell |
| 2 x DS18B20 and a 4.7 kΩ resistor | No | Hot outlet and cold inlet pipes |
| Breakout for the 12-pin FPC connector of the display | Only with probes | See [docs/wiring.md](docs/wiring.md) |
| Printed mount and drilling template | No | For one model of water heater only, and with a hole to drill in it: see [hardware/README.md](hardware/README.md) |

## Requirements

- **ESPHome 2026.12.0 or newer** (checked on the board with 2026.12.3).
- **Home Assistant** with the [TankWise](https://github.com/horizonteroot/ha-tankwise) integration set up and working, **version 0.34.0 or later**. With an earlier TankWise use [version 0.3.0](https://github.com/horizonteroot/esphome-tankwise-dial/releases/tag/v0.3.0) of the dial: each one calls actions the other TankWise does not have.
- A 2.4 GHz WiFi network.

No automations, scripts or helpers are needed in Home Assistant. One automation is optional: [waking the screen with a motion sensor](#wake-the-screen-with-a-motion-sensor).

## Installation

1. **Copy the folder.** Download this repository and copy it whole into your ESPHome configuration folder (`tankwise-dial.yaml`, `packages/`, `lang/`, `dial/` and `fonts/` must stay together).
2. **Create your secrets.** Copy `secrets.example.yaml` to `secrets.yaml` (or merge it into the one you have) and fill in the WiFi name and password, an API encryption key and a password for the fallback access point.
3. **Edit the substitutions** at the top of `tankwise-dial.yaml`. For a first try you only need `language`, `tankwise_prefix` (if your TankWise entities do not start with `tankwise_`) and `appointment_id` / `appointment_name`. They are all [listed below](#substitutions).
4. **Install over USB.** The board has no USB-C socket in sight: connect it with the USB cable that comes in the box. Run `esphome run tankwise-dial.yaml`, or use *Install* in ESPHome Device Builder. Later updates go over WiFi.
5. **Add it to Home Assistant.** It is discovered on its own (*Settings > Devices & services*); enter the API encryption key if asked.
6. **Allow it to send orders.** In *Settings > Devices & services > ESPHome*, open *Configure* on the dial and turn on **Allow the device to perform Home Assistant actions**. Without this the dial shows everything but every order ends in *Not applied*, and the Plan screen stays empty.
7. Go through [docs/hardware-checklist.md](docs/hardware-checklist.md).

If the dial cannot join your WiFi it opens its own access point (named after the device) with a page to enter the network.

**After an update over WiFi, leave the dial powered for more than a minute (two is better) before you unplug it.** ESPHome only takes the new version as good once it has run for a while. If the power goes before that, it counts the update as failed and goes back to the previous version by itself.

## Substitutions

All of them are at the top of [tankwise-dial.yaml](tankwise-dial.yaml).

### Device and TankWise

| Substitution | Default | What it is for |
|---|---|---|
| `device_name` | `tankwise-dial` | Hostname and ESPHome node name |
| `friendly_name` | `TankWise Dial` | Name shown in Home Assistant |
| `language` | `en` | Language of the screens and of the entity names: `en` or `es` |
| `tankwise_prefix` | `tankwise` | Prefix of the TankWise entities (`sensor.<prefix>_available_liters`) |
| `tankwise_entry_id` | *(empty)* | Only with several water heaters in TankWise: the config entry ID of this one, so orders go to it alone |
| `appointment_id` | `morning` | The appointment edited on the Appointment screen: the part of its entity between the prefix and `_liters` (`number.tankwise_morning_liters` → `morning`). Empty = no Appointment screen |
| `appointment_name` | `Morning` | Its name on the screen. Keep it short |
| `shower_liters` | `40` | Liters of one shower, at the shower temperature set in TankWise |
| `hot_water_meter_entity` | *(empty)* | Home Assistant entity of a hot water meter, in liters (a total that only grows). Empty = no Shower screen |
| `shower_end_delay` | `60s` | The Shower screen ends this long after the meter stops |
| `currency` | `€` | Shown next to the cost of a planned heating |

### Screen

| Substitution | Default | What it is for |
|---|---|---|
| `screen_timeout` | `60s` | The screen turns off after this long without use. `0s` = always on |
| `brightness_day` | `100` | Backlight during the day, in % |
| `brightness_night` | `10` | Backlight at night, in % |
| `night_start`, `night_end` | `22:00`, `07:00` | Night hours: the Night screen and `brightness_night`. To have no night mode at all, give both the same value (for example `00:00` and `00:00`) |
| `display_rotation` | `0` | Turns the picture: `0`, `90`, `180` or `270`. A touch anywhere is a press, so the touch needs no turning. The [printed mount](hardware/README.md) needs `180` |
| `led_brightness` | `40` | The 5 LEDs, in %. `0` = always off |
| `led_cold_temperature` | `38` | With the tank at this many °C or less the LEDs are blue. At the cut-off temperature they are orange-red |
| `led_water_end_delay` | `35s` | The blue blink ends this long after the last liter. Keep it above two updates of your hot water meter |
| `led_off_delay` | `never` | `never` = the LEDs stay lit while the screen is off. A duration (`0s`, `30s`, `3min`, `1h`) = they turn off this long after the screen does, and come back with it. See [The LEDs](#the-leds) |
| `feedback` | `true` | Short flash of the LEDs on each press and when TankWise confirms an order |
| `boot_min_time` | `3s` | The start-up logo stays at least this long |
| `boot_timeout` | `15s` | Without connection for this long after start-up, the dial goes to Offline (and keeps trying) |

### Hardware adjustments

| Substitution | Default | What it is for |
|---|---|---|
| `ring_reversed` | `false` | `true` if turning right goes down |
| `ring_resolution` | `1` | `1`, `2` or `4`: raise it if one click of the ring does nothing |
| `display_color_order` | `BGR` | `RGB` if red and blue are swapped |
| `display_invert_colors` | `true` | `false` if the picture looks like a negative |
| `display_spi_speed` | `20MHz` | Speed of the display bus |
| `animation_fps` | `20` | Frames per second of the moving water |
| `wave_detail` | `2` | `2` = two waves, `1` = one, `0` = a flat line. Lower it if the water is slow |
| `touch_swap_xy`, `touch_mirror_x`, `touch_mirror_y` | `false` | Touch orientation. A touch anywhere is a press, so today it only matters for the logs |

### Probes (optional)

| Substitution | Default | What it is for |
|---|---|---|
| `probe_tank` | `false` | Thermocouple in the thermowell, read with a MAX31856 |
| `probe_tank_type` | `T` | Thermocouple type: B, E, J, K, N, R, S or T |
| `probe_tank_offset` | `0.0` | Added to the reading, in °C |
| `probe_outlet` | `false` | DS18B20 on the hot water outlet |
| `probe_outlet_address` | `0x0` | Its 1-Wire address. `0x0` = the only probe on the bus |
| `probe_outlet_offset` | `0.0` | Added to the reading, in °C |
| `probe_inlet` | `false` | DS18B20 on the cold water inlet |
| `probe_inlet_address` | `0x0` | Its 1-Wire address. With two probes both addresses are needed (they are printed in the log at start-up) |
| `probe_inlet_offset` | `0.0` | Added to the reading, in °C |
| `probe_interval` | `10s` | How often the probes are read |

## How to use it

There are two gestures: **turn** the ring and **press** it (pressing the ring or touching the glass is the same).

| Where | Turn | Press |
|---|---|---|
| Rest | Pick a temperature to heat to, from the current one up to the cut-off temperature. The water rises to show the showers you would get | Next screen |
| After turning | Keep adjusting. About a second after you stop, a 3-second countdown starts and then the order is sent | Cancel: nothing is sent |
| Heating that you asked for | | Cancel it |
| Plan | Move through the events of the next 24 hours: grid heatings (time, duration, cost), appointments (liters, temperature reached), solar window | Next screen |
| Appointment | Change its liters, 5 at a time | Save if changed, next screen |
| Probes | | Next screen |
| Mode | Auto, Eco, Comfort, Holiday, Off | Apply if changed, back to Rest |

- The screens go round in this order: Rest → Plan → Appointment → Probes → Mode → Rest. After 15 seconds without touching anything the dial goes back to Rest and **does not** save what was being edited.
- The dial picks its resting screen by itself: heating, solar heating, shower, warning or night, in that order of importance.
- When the screen is off, the first gesture only turns it on.
- With TankWise in Off mode the ring does not offer to heat, because TankWise would refuse.
- Without connection the dial is read-only: it shows the outlet temperature if it has its own probe, and pressing shows the probes.

There is no buzzer: a short flash of the LEDs acknowledges each press and each confirmed order, and the ring marker gives a visible bump at either end of the range. `feedback: "false"` turns the flashes off.

### The LEDs

| Light | What it means |
|---|---|
| Blue, one blink per second | Hot water is running (needs `hot_water_meter_entity`). Any tap counts, not only a shower |
| Orange-red, blinking | Heating. One blink per second at the full power TankWise has learned; slower with less power, down to one every 5 seconds. Without a power reading, one per second |
| Yellow, blinking | The same, with solar surplus only |
| Steady, blue to green to orange-red | Not heating. The colour is the mean temperature of the tank |
| Off | The **LED lights** switch is off, there are no data from TankWise, or the screen has been off for `led_off_delay` |

By default (`led_off_delay: never`) they do not follow the screen: they stay lit while it is off, also at night. In a bedroom that can be a nuisance, so `led_off_delay` can be a duration instead:

- The LEDs turn off that long after the screen turns off, with a fade of about 2 seconds. `0s` = together with the screen.
- They turn off whatever the water heater is doing, also while it heats or hot water runs.
- They come back, in about half a second, when the screen turns on: a gesture, the **Display** switch or a motion sensor.
- The **LED lights** switch still has the last word: while it is off they are always off.
- After a restart the screen counts as just turned on.
- The LEDs only follow a screen that turns off. With `screen_timeout: 0s` it never does by itself, so they stay lit too, unless you turn the **Display** switch off.

The blue light is as quick as your meter: with one that reports whole liters every 15 seconds it starts up to 15 seconds late, or more with a small flow.

## Entities in Home Assistant

| Entity (English) | What it is |
|---|---|
| Switch **Display** | The real state of the screen. Turn it off or on from Home Assistant; turning it on while it is on restarts the time-out |
| Switch **LED lights** | Turns the 5 LEDs on and off. Off = always off, whatever `led_off_delay` says. On the first time; after a restart, as it was left |
| Sensors **Chip temperature**, **WiFi signal**, **Uptime** | Diagnostics |
| Binary sensor **Display problem** | Diagnostic. On when the firmware knows nothing can be shown: the screen driver or LVGL did not start, or there was no memory for the picture. While it is on the ring, the touch and the push button are ignored and no order is sent to TankWise; WiFi, the probes and updates keep working. **It cannot see a loose cable, a dead panel or a dead backlight:** the screen never answers back |
| Sensor **Frame rate** | Diagnostic, disabled by default |
| Sensors **Tank probe**, **Outlet probe**, **Inlet probe** | Only for the probes you enable. Point TankWise at them if you want it to use them |

**Entity IDs depend on the language.** ESPHome derives them from the entity names, so with `language: es` the switch is `switch.tankwise_dial_pantalla` instead of `switch.tankwise_dial_display`. Choose the language before you build anything on these entities; changing it later creates new entities.

### Wake the screen with a motion sensor

Optional. Each time there is motion the screen turns on, or stays on for another `screen_timeout`:

```yaml
automation:
  - alias: Wake the TankWise Dial on motion
    triggers:
      - trigger: state
        entity_id: binary_sensor.bathroom_motion
        to: "on"
    actions:
      - action: switch.turn_on
        target:
          entity_id: switch.tankwise_dial_display
```

## Desktop preview

The same screens run on a computer, with simulated data, in an SDL window (macOS: `brew install sdl2`; Debian/Ubuntu: `apt install libsdl2-dev`):

```bash
esphome run dev/preview.yaml                  # English
esphome -s language es run dev/preview.yaml   # Spanish
```

Left / Right turn the ring, Space presses it, N jumps to the next of the 14 screens, D toggles the Display switch and O the connection. The images of this README are made with `python dev/screenshots.py en docs/images`, which runs the preview tour itself and never reuses a picture from an earlier run.

## Troubleshooting

| Symptom | What to check |
|---|---|
| Black screen | Display power is GPIO1 and must be on before the screen starts: check that `packages/hardware.yaml` was not changed. Look at the log over USB |
| Black screen and **Display problem** is on | The firmware could not start the screen and has stopped listening to the ring and the button on purpose. The reason is one error line in the log (`Display problem (…)`). Restart; if it comes back, the log over USB says which part failed |
| The picture is upside down or on its side | `display_rotation` |
| Wrong colours | Red and blue swapped: `display_color_order: RGB`. Negative picture: `display_invert_colors: "false"` |
| Stays on *Connecting*, then *Offline* | The dial is not added to Home Assistant yet, the API key differs, or `tankwise_prefix` does not match your entities (the dial needs `sensor.<prefix>_available_liters`) |
| Every order ends in *Not applied* | *Allow the device to perform Home Assistant actions* is off (step 6), TankWise is older than 0.34.0 (this version calls `tankwise_heater.boost` and `tankwise_heater.cancel_boost`; the Home Assistant log says the action was not found), or TankWise refused the order: see the Home Assistant log |
| The Plan screen shows `--` | Same setting as above: the plan is read with the `tankwise_heater.get_plan` action, which needs TankWise 0.34.0 or later. A line `Plan not received` in the log says why it could not be read |
| After an update over WiFi the old version is back | The dial lost power less than a minute after the update, so ESPHome took it as failed and went back. Update again and leave it powered for two minutes |
| The LEDs go dark with the screen, or never do | `led_off_delay` |
| The ring goes the wrong way, or needs two clicks | `ring_reversed`, `ring_resolution` |
| The water moves in jumps | Enable the *Frame rate* sensor to measure it, then lower `wave_detail` or `animation_fps` |
| The night screen comes at the wrong time | The clock comes from Home Assistant; the time zone is the one of the computer that compiled the firmware |
| A probe shows `--` | Wiring, type or address. An invalid reading is published as unavailable on purpose, never as 0 |
| No Appointment or Shower screen | `appointment_id` or `hot_water_meter_entity` is empty |

## Limitations

- **A screen that broke without the firmware knowing is not detected.** The display is only written to, never read: with a loose cable, a dead panel or a dead backlight the firmware believes it is drawing, *Display problem* stays off and the ring still sends orders. Unplug it until it is repaired.
- **Not everything has been checked on the real device**: what has and what has not is in [Status](#status-running-on-the-real-device-not-all-of-it-checked).
- One dial follows one water heater and edits one appointment.
- English and Spanish only. Adding a language is one more file in `lang/` with the same keys.
- Entity IDs change with the language.
- There is no sound or vibration.
- The plan is refreshed when TankWise recalculates it and every 5 minutes, not continuously.
- Touch is only used as a press. There are no swipes.

## Tests

```bash
c++ -std=c++17 -o /tmp/test_core tests/test_core.cpp && /tmp/test_core   # behaviour and drawing
pip install -r tests/requirements.txt && pytest tests                    # languages, texts that fit, configuration, plan, printed parts
```

The plan tests read the answer of Home Assistant with the real ArduinoJson: they find it in the build folder of a firmware you compiled before, and are skipped without it. GitHub Actions runs everything and compiles the firmware in the four combinations of language and probes, two of them with `display_rotation: "180"` and `led_off_delay: 3min`.

The code shared with esphome-tankwise-knob, and how to compare the two, is in [docs/shared-code.md](docs/shared-code.md).

## Credits and licence

- Code: [MIT](LICENSE) © Horizonte Root.
- Font: [Barlow Semi Condensed](https://github.com/jpt/barlow) by Jeremy Tribby, under the SIL Open Font License 1.1 ([fonts/OFL.txt](fonts/OFL.txt)).
- Pin assignments were checked against Elecrow's documentation for the CrowPanel 1.28" and against [flavio-fernandes/crowpanel-esphome](https://github.com/flavio-fernandes/crowpanel-esphome). No code was copied from either.
