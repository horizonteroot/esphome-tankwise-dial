# Wiring the optional probes

The dial works without any probe: it then shows the temperatures TankWise has. Wire probes only if you want the dial to measure them itself and publish them to Home Assistant.

> **Checked on the real device:** the tank probe, a type T thermocouple with a MAX31856, wired as below. **Not checked yet:** the two DS18B20 probes. The pins come from the documentation of the board: check them against the schematic of your unit before connecting anything.

## ⚠️ Before you start

- A water heater works at **230 V**. **Do not open it** and do not touch its thermostat, its thermal cut-out or its safety valve. The probes go in the thermowell (the dry pocket made for a sensor) and on the outside of the pipes: nothing here needs the electrical cover to be removed. If your heater has no accessible thermowell, leave the tank probe out.
- The pipes can be hot enough to burn.
- **Measure before you connect. Do not skip this.** With the display powered and the probes *not* connected, find with a multimeter which pins of your breakout are 5 V and which are GND, and write it down. Connect nothing until the 5 V and the GND you measured are where the tables below say. A mistake here puts 5 V the wrong way round into the probes, or into a pin of the ESP32-S3 that only stands 3.3 V, and destroys the probes and possibly the display.
- **The numbers printed on the breakout may be reversed.** A flat cable with its contacts on opposite sides at each end reverses the numbering: pin n of the display comes out on pin 13 - n of the breakout (1 on 12, 2 on 11, and so on). A cable inserted the other way round, or a breakout numbered from the opposite end, does the same. 5 V (pins 1, 2) and GND (pins 11, 12) are at opposite ends, so a reversed numbering swaps them exactly. Trust what you measured, not what is printed.
- Connect and disconnect with the display unpowered.

## The 12-pin FPC connector

| FPC pin | Signal | Used for |
|---|---|---|
| 1, 2 | 5 V | Supply of the MAX31856 board, pull-up of the 1-Wire bus |
| 3 | GPIO4 | MAX31856 clock (SCK) |
| 4 | GPIO12 | MAX31856 data out (SDO / MISO) |
| 5 | GPIO44 | 1-Wire bus of the DS18B20 probes |
| 6 | GPIO43 | Not used |
| 7 | GPIO39 | MAX31856 chip select (CS) |
| 8 | GPIO38 | MAX31856 data in (SDI / MOSI) |
| 9, 10 | USB | Not used. Leave them unconnected |
| 11, 12 | GND | Ground |

The connector is small: use a breakout board for a 12-pin flat cable that matches its pitch (see Elecrow's documentation for the board).

## Voltage levels

- The ESP32-S3 works at **3.3 V** and its pins are **not 5 V tolerant**.
- **FPC pins 5, 6, 7 and 8 (GPIO44, GPIO43, GPIO39, GPIO38) go through a level shifter** on the board (schematic V1.0: one BSN20 per line, with 10 kΩ to 3.3 V on the ESP32 side and 10 kΩ to 5 V on the connector side). On the connector they are 5 V signals. The shifter is slow, which is why the MAX31856 has its own bus at 200 kHz.
- **FPC pins 3 and 4 (GPIO4, GPIO12) are wired straight to the ESP32-S3: never put more than 3.3 V on them.**
- FPC pins 1 and 2 are 5 V straight from the supply of the board. They do not depend on any GPIO (GPIO2 only switches the 5 V of the separate UART and I2C connectors, which this project does not use).
- Use a MAX31856 **breakout board with its own regulator and level shifting** (the common ones accept 3 to 5 V). Its data output (SDO) is then a 3.3 V signal, which is what GPIO12 needs, since that pin has no level shifter. **If the SDO pin of your board swings to 5 V, do not connect it to GPIO12**: measure it first, with the board powered and nothing else connected.
- The 1-Wire bus (FPC pin 5) is on the 5 V side of the level shifter, so its 4.7 kΩ pull-up goes to 5 V (FPC pin 1 or 2) and the DS18B20 probes are powered at 5 V.
- All of this is from the V1.0 schematic. **Your board may be another revision: measure before connecting**, as explained at the top. With the display powered and nothing connected, pins 1 and 2 must read 5 V against pins 11 and 12, and pin 5 must idle at about 5 V. If it idles at 3.3 V your board has no level shifter there: do not pull the 1-Wire bus up to 5 V, and check the schematic of your revision before going on.

## Tank probe: thermocouple and MAX31856

| MAX31856 board | FPC pin |
|---|---|
| VIN | 1 or 2 (5 V) |
| GND | 11 or 12 |
| SCK | 3 (GPIO4) |
| SDO | 4 (GPIO12) |
| SDI | 8 (GPIO38) |
| CS | 7 (GPIO39) |

- Screw the thermocouple to the terminals of the board minding its polarity. A reversed thermocouple reads temperatures that fall when the water heats up.
- Set `probe_tank: "true"` and `probe_tank_type` to the type of your thermocouple (T by default).
- Keep the thermocouple cable away from mains cables. The mains filter is set to 50 Hz.
- Push the tip to the bottom of the thermowell. A little thermal paste helps.

## Pipe probes: two DS18B20

| DS18B20 | Connection |
|---|---|
| VDD (red) | 5 V (FPC 1 or 2) |
| GND (black) | GND (FPC 11 or 12) |
| DATA (yellow) | FPC 5 (GPIO44), both probes on the same wire |
| 4.7 kΩ resistor | Between DATA and 5 V |

- Strap each probe to its pipe (hot outlet, cold inlet) close to the tank, with good contact, and cover it with pipe insulation. A probe in the air reads the room.
- With **one** probe, leave its address at `0x0`.
- With **two**, each needs its address: enable one of them with `0x0`, look at the log at start-up (the bus lists the addresses it finds, connecting one probe at a time tells you which is which) and write them in `probe_outlet_address` and `probe_inlet_address`.
- GPIO44 is the RX pin of the first serial port. That is why the logs of this firmware go over USB and not over that port.

## Calibration

Each probe has an offset (`probe_tank_offset`, `probe_outlet_offset`, `probe_inlet_offset`) that is added to its reading. Compare with a thermometer you trust and correct the difference.

## What a failure looks like

A reading that is missing or out of range (a loose wire, an open thermocouple) is published as *unavailable* in Home Assistant and shown as `--` on the dial. It is never published as 0 or frozen at the last value. The probes keep being read when the screen is off and when Home Assistant is not reachable.
