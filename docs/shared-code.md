# Code shared with esphome-tankwise-knob

The dial and esphome-tankwise-knob (the same controller on a Waveshare ESP32-S3-Knob-Touch-LCD-1.8; its repository is not published yet) are the same controller on two boards. Everything that does not depend on the board (what TankWise says, the calculations, the screens as states, the orders and when they are sent, the picture) lives in files that are **the same file, byte for byte, in both repositories**. A change in one of them belongs in both, in the same session, with the tests of both.

`dev/compare-shared.sh` compares them with a copy of the knob next to this folder (`../esphome-tankwise-knob`) and lists the ones that differ. It is a local tool: the workflow cannot run it, because it only has this repository. Run it before every push that touches one of these files.

## The shared files

| Here | In the knob | What it is |
|---|---|---|
| `dial/twd_core.h` | `knob/twd_core.h` | Behaviour: data from TankWise, calculations, the 14 screens as states, orders, time-outs. Plain C++ |
| `dial/twd_render.h` | `knob/twd_render.h` | The picture: water, rings, logo. Plain C++, any screen size |
| `dial/twd_esphome.h` | `knob/twd_esphome.h` | Glue between the two above and LVGL |
| `dial/twd_plan.h` | `knob/twd_plan.h` | Reads the plan from the answer of Home Assistant. The only file that needs ArduinoJson |
| `packages/tankwise.yaml` | same path | Entities and actions of TankWise |
| `packages/appointment.yaml` | same path | The appointment of the Appointment screen |
| `packages/water_meter.yaml` | same path | The hot water meter of the Shower screen |
| `packages/none.yaml` | same path | Empty package |
| `fonts/*` | same path | Barlow Semi Condensed and its licence |
| `LICENSE` | same path | MIT |

Since version 0.1.1 of both, the files are identical: thirteen of them since `twd_plan.h` was added (0.3.0 here, 0.1.3 in the knob).

## One file, two boards

The shared code has no `#ifdef` for either board. What differs is chosen from outside:

| What | Here | In the knob |
|---|---|---|
| Size of the picture | 240, the size of the design: `twd_render.h` looks for a `twd_board.h` next to it and there is none here | `knob/twd_board.h` defines `TWD_SIZE 360` |
| Flashes of the LEDs (`Flash`, `Dial::pop_flash()`) | Read every frame in `packages/ui.yaml` | Never read: that board has no lights |
| Vibration (`Haptic`, `Dial::pop_haptic()`) | **Off**: never read. The core still notes what a hand would feel; nothing here asks for it | Read every frame and passed to its haptic driver |
| Last outlet temperature and its age on the Offline screen (`Config::offline_hold_ms`) | **Off**: 0, the default. Offline shows the dial's own probes, and `--` without them | 30 minutes |
| Bottom temperature from an entity (`Config::bottom_from_entity`, `Remote::bottom`) | **Off**: the default. The Probes screen shows the dial's own probe or the layer TankWise estimates | On, fed by its `packages/bottom_probe.yaml` |
| Local probes (`Config::has_local_*`, `Dial::local_*`) | Set from the `probe_*` substitutions | Off, the default: the board has none |

The defaults in `twd_core.h` are this firmware's behaviour; `tests/test_core.cpp` checks that what only the knob has stays off (`test_knob_only_features_off`).

## What changed in the picture from 0.1.0

Version 0.1.0 had its own `twd_render.h`, for 240 px only. The shared one draws at any size, works out arcs without an `atan2` per pixel and redraws only the part that changed. At 240 px it draws the same design. The two were compared pixel by pixel on the 14 screens, at five moments of each animation, with the same simulated data and clock:

| Screens | Pixels that differ, of 57 600 | By how much |
|---|---|---|
| Start-up, Mode, Warning, Night | 0 | |
| Rest, Turn, Release, Heating, Solar, Shower, Appointment, Probes, Offline | 25 to 83 | One step of one colour channel (the smallest difference the screen can show), on the edges of the rings |
| Plan | 187 | The two ends of each segment of the 24-hour ring. 0.1.0 smoothed a flat end on its outer side only, so a segment was up to half a pixel longer; now the end is smoothed evenly on both sides |

Texts are LVGL labels, declared in `packages/ui.yaml`, and did not change.

## What is not shared

| Here | Why |
|---|---|
| `packages/hardware.yaml`, `packages/device.yaml` | The board: screen, ring, push button, LEDs |
| `dial/twd_leds.h`, `packages/water_meter_leds.yaml` | What the 5 LEDs say, and when they turn off with the screen. The knob has none. `Frame::led` of the shared core is not used here any more |
| `packages/probes.yaml`, `packages/probes/` | The local probes. The knob has an optional Home Assistant entity instead |
| `packages/ui.yaml` | The widgets at the size of the design, the LEDs and their switch. The knob's are 1.5 times bigger and drive a vibration motor |
| `lang/*.yaml` | "Press" instead of "Tap"; the knob has a few texts more |
| `dev/twd_sim.h`, `tests/` | Each repository tests the options it runs with |
| `hardware/` | The printed mount is for this display |

The knob's touch screen, vibration and ring component have no counterpart here.
