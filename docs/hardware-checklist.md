# Hardware checklist

This firmware has not run on the real display. This is the list of what has to be checked on it, in order, and what to change when something is not right. Keep the USB cable connected and the log open (`esphome logs tankwise-dial.yaml`) while you go through it.

Substitutions are at the top of `tankwise-dial.yaml`; pins are in `packages/hardware.yaml`.

## 1. Start-up

- [ ] The *Display problem* binary sensor is off, and the log has no `Display problem` line.
- [ ] The screen is not black. *If it is: display power (GPIO1, `enable_pin`) or the backlight (GPIO46).*
- [ ] No white or garbage flash before the logo: the backlight comes on with the first picture already drawn.
- [ ] The logo appears quickly after power-on (note how many seconds), stays at least 3 s and shows *Connecting*.
- [ ] The device boots every time, also after a power cut (GPIO45 and GPIO46 are strapping pins shared with the ring and the backlight).
- [ ] With Home Assistant stopped, it goes to *Offline* after 15 s and connects by itself when Home Assistant returns.

## 2. Colours and picture

- [ ] Hot water is orange-red on top and cold water is blue below. *Swapped: `display_color_order: RGB`.*
- [ ] The background is black, not white. *Negative: `display_invert_colors: "false"`.*
- [ ] The picture is centred, upright and not mirrored (read the texts).
- [ ] The edge of the circle is clean and no text touches the ring.
- [ ] No tearing or random pixels. *If there are: lower `display_spi_speed`.*

## 3. Ring and button

- [ ] Turning right raises the temperature. *Otherwise: `ring_reversed: "true"`.*
- [ ] One click of the ring is one degree. *Two clicks per degree, or two degrees per click: `ring_resolution`.*
- [ ] Pressing the ring changes screen once per press (no double presses).
- [ ] The marker bumps visibly at both ends of the range.

## 4. Touch

- [ ] A touch on the glass acts as a press.
- [ ] A touch does not count twice, and holding a finger down does not repeat.
- [ ] Optional: with a more detailed log level, the touch coordinates match where you touch. *Otherwise: `touch_swap_xy`, `touch_mirror_x`, `touch_mirror_y`.*

## 5. LEDs and board LED

- [ ] Not heating, the 5 LEDs are steady, in a colour between blue and orange-red. *Red and green swapped: `channel_colors` of the LED strip.*
- [ ] Heating from the grid: orange-red, one blink per second, rising and falling smoothly.
- [ ] Heating with surplus: yellow, and slower with less power.
- [ ] A hot tap open: blue, one blink per second, and it ends about `led_water_end_delay` after the last liter. *It stops and starts during a shower: raise it.*
- [ ] Orange-red and yellow are easy to tell apart, and the steady light has no visible grain. *Colours: `dial/twd_leds.h`.*
- [ ] The *LED lights* switch turns them off and on; after a power cut it is as you left it.
- [ ] The brightness is comfortable. *`led_brightness`.*
- [ ] The flash on each press is visible but short.
- [ ] The LED of the board (GPIO40, lit by a low level) stays off at all times.

## 6. Frame rate

- [ ] Enable the *Frame rate* sensor in Home Assistant and read it on the Rest screen: the target is 20.
- [ ] Read it on the Heating and Solar screens, which redraw more.
- [ ] The level rises smoothly while turning the ring.
- [ ] *If it does not reach 20: `wave_detail: "1"`, then `"0"`, then a lower `animation_fps`. Raising `display_spi_speed` also helps if the picture stays clean.*
- [ ] The ring still answers at once while the water moves.

## 7. Orders to TankWise

- [ ] *Allow the device to perform Home Assistant actions* is on.
- [ ] Turn, wait for the countdown: TankWise starts a boost to that temperature, **once** (check the TankWise logbook).
- [ ] Turn, then press during the countdown: nothing reaches TankWise.
- [ ] Press while it heats: the boost is cancelled.
- [ ] Change the mode and the liters of the appointment: both change in Home Assistant.
- [ ] Open the Mode screen, change the mode from Home Assistant, press without turning: the dial shows the new mode and does not put the old one back. The same with the liters of the appointment on the Appointment screen.
- [ ] Turn the option off again and send an order: after 5 s the dial shows *Not applied* and goes back.
- [ ] The Plan screen shows the same heatings, appointments and solar window as TankWise.
- [ ] The cost, the times and the decimal separator are right for your language.

## 8. Screen off and on

- [ ] The screen turns off after `screen_timeout`; the LEDs stay lit.
- [ ] The first gesture only turns it on.
- [ ] The *Display* switch in Home Assistant follows the real state, and works both ways.
- [ ] Turning the switch on while the screen is on restarts the time-out.
- [ ] The screen does not turn off in the middle of a countdown.
- [ ] At night (`night_start` to `night_end`) the Night screen appears with the low brightness, at the right local time.
- [ ] After a night off, the device is still connected and the uptime has not reset.

## 9. Connection

- [ ] Restart Home Assistant: the dial goes to *Offline* (grey water, `--`) and comes back alone.
- [ ] Turn the WiFi off for a few minutes: the same.
- [ ] Turn the ring while offline, then reconnect: **no boost is sent late.**
- [ ] Disable the TankWise integration: the dial does not show old values as current.
- [ ] Wrong WiFi password: the fallback access point appears.
- [ ] An update over WiFi works.

## 10. Probes (only if fitted)

- [ ] 5 V and GND were measured on the breakout **before** connecting (see [wiring.md](wiring.md)).
- [ ] With nothing connected, FPC pin 5 idles at about 5 V (pins 5 to 8 have a level shifter on board V1.0). *At 3.3 V the board is another revision: do not pull the 1-Wire bus up to 5 V.*
- [ ] The data output (SDO) of the MAX31856 board, measured before connecting it, never exceeds 3.3 V: FPC pins 3 and 4 go straight to the ESP32-S3.
- [ ] The MAX31856 reads room temperature, and rises when you hold the tip.
- [ ] Unplug the thermocouple: the sensor becomes unavailable within a minute, never 0.
- [ ] Each DS18B20 has the right address (warm one with your hand).
- [ ] Unplug a DS18B20: unavailable, never 0 and never frozen.
- [ ] The probes keep updating in Home Assistant with the screen off.
- [ ] With Home Assistant stopped, the Probes screen still shows the local readings.
- [ ] The log over USB still works (GPIO44 is shared with the serial RX pin).
- [ ] The chip temperature stays reasonable with the screen always on.

## 11. Memory

- [ ] After a day, the device has not restarted (uptime) and the log shows no memory warnings.
