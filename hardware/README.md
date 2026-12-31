# Printed parts: a mount for one water heater

Two optional parts: a **mount** that puts the display where the thermostat knob of the water heater was, and a **drilling template** for the hole the cable goes through.

**Nobody has to drill anything.** The dial works just the same on a table or on a wall. Read all the warnings before you decide.

## ⚠️ Warnings

- **There is 230 V behind that front panel.** Drilling it modifies an appliance connected to the mains: it can void the warranty and leave the heater unsafe. It must only be done by a **qualified electrician**, with the water heater **disconnected at the consumer unit** and after **checking that no voltage is present**. "Off" in an app or in Home Assistant is not disconnected.
- **Drill with the front panel removed, looking at what is behind it.** That the spot is clear in one water heater does not mean it is clear in another.
- **Do not touch, bridge or disable the thermostat, the thermal cut-out or the safety valve.** The mount only replaces the knob: the shaft stays as it is.
- **With the mount fitted the thermostat cannot be turned.** Set it before you fit the mount, keep the knob, and remember that at a high setting the water scalds: fit a **thermostatic mixing valve**.
- **Only the 5 V USB cable goes through the hole**, with a grommet and an insulating sleeve rated for mains voltage along the whole inner run, and touching nothing hot. The route is the electrician's decision.
- **No board, adapter, charger or connection goes inside the water heater.** The flat cable of the probes does not either: it is usually rated for 60 V only. The probes and their board go outside, in a closed box.
- **The display is not protected against water.** Keep it away from splashes and power it from an approved 5 V charger.

## The one water heater it fits

The parts were made for **one model: Edesa TRE 100**. The mount was printed and fitted on that model and fits without rework. **It has not been tried on any other.**

Measure yours before printing. If any of these is different, the parts are of no use to you:

| What | Size |
|---|---|
| Oval neck of the knob | 16.5 x 20 mm |
| How far the neck stands out | 10.5 mm at the top, 12.5 mm at the bottom |
| Raised ring around it | 40 mm across, 2.8 mm high |
| Slope of the panel | 16° |
| Pilot light | About 27 mm below the centre of the knob |
| Lower edge of the panel | About 38 mm below the centre of the knob |

## The mount

| | |
|---|---|
| ![The mount from the front](../docs/images/mount-front.jpg) | ![The mount from the back](../docs/images/mount-back.jpg) |

Files: [tankwise-dial-mount.3mf](tankwise-dial-mount.3mf), [tankwise-dial-mount.stl](tankwise-dial-mount.stl). Size: 66.6 x 50.4 x 22.6 mm.

Printed like this:

| Setting | Value |
|---|---|
| Material | PETG |
| Nozzle | 0.4 mm |
| Layer height | 0.2 mm |
| Walls | 4 |
| Infill | 60 % |
| Supports | On |
| Orientation | The face that rests on the water heater, on the bed |

The `.3mf` already carries the layer height, walls, infill and supports. The `.stl` carries no settings.

Fitting it:

1. Fix the display to the mount with two M2 x 3.5 mm screws. They go in from the water heater side, so they go in **before** the mount is fitted.
2. Push the mount straight onto the oval neck. It is a press fit: no glue, and it does not turn the shaft.
3. The display ends up with its USB connector at the bottom left, so set `display_rotation: "180"` in `tankwise-dial.yaml`.
4. The pilot light of the water heater shows through the window of the mount. Do not cover it.

The mount covers the hole for the cable completely and has no other way out for it: **without the hole, the cable cannot leave the mount.**

## The drilling template

| | |
|---|---|
| ![The template from the front](../docs/images/template-front.jpg) | ![The template from the back](../docs/images/template-back.jpg) |

Files: [tankwise-dial-drilling-template.3mf](tankwise-dial-drilling-template.3mf), [tankwise-dial-drilling-template.stl](tankwise-dial-drilling-template.stl). Size: 64.2 x 50.4 x 17 mm. Its `.3mf` carries the same settings as the mount's.

- It goes on the same oval neck, with the pilot light centred in its window.
- It guides a 3 mm drill bit. The hole is then widened to 9 mm.
- The centre of the hole is 18.2 mm to the left of the centre of the neck and 26.2 mm below it.

All the warnings above apply to this hole.

## Licence

[MIT](../LICENSE), like the rest of the project, and without any warranty: you are responsible for your own installation.
