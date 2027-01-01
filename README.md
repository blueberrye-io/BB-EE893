# BB-EE893

Arduino library for the **EE893** CO2 module of E+E Elektronik and other sensors with the **E2 interface**
(EE892, EE871, EE03, EE07, ...).

The EE893 measures CO2 optically with two wavelengths (NDIR dual beam). The second wavelength serves as a
reference, so that ageing of the lamp cancels out.

> **Status: 2.0.0 beta.** The library is tested on a PC against a simulated sensor that follows the E2
> specification. It has not yet run on real hardware. The sketches from 2015 that did run on an Arduino
> are kept in `extras/sketches_2015/`.

## Why a new version

E2 looks like I2C but is much slower: the clock must stay between 500 and 5000 Hz. The sketches of 2015
slowed the hardware I2C of an ATmega down by writing to its registers, which works on AVR boards only.

This library generates the clock itself on two ordinary digital pins:

- no hardware I2C needed, runs on every board with 5 V logic
- several sensors with the same address share one clock line and get one data line each
- every answer is checked against its checksum, and errors are reported as codes
- reads the serial number, firmware version, adjustment date and measuring interval of a sensor

## Wiring

| EE893 | Arduino |
|:---|:---|
| supply | 5 V (4.75 to 7.5 V) |
| GND | GND |
| clock | any digital pin, shared by all sensors |
| data | any digital pin, one per sensor |

- The bus high level must be 3.6 to 5.2 V. A 3.3 V board needs level shifters.
- Pull-ups of 4.7 to 100 kOhm are required. The ones built into an AVR (20 to 50 kOhm) are enabled by
  default; pass `false` as third argument of `E2Bus` if you fit resistors.
- A sensor draws about 120 mA for 0.35 s while it measures and up to 1.2 A for a fraction of a millisecond
  when it wakes up. Power more than a few sensors from a separate 5 V supply, not from the Arduino.

## Use

```cpp
#include <E2Bus.h>

E2Bus bus(2);              // clock on pin 2, 1000 Hz
E2Sensor sensor(bus, 3);   // data on pin 3

void setup() {
  Serial.begin(115200);
  bus.begin();
  sensor.begin();
}

void loop() {
  uint16_t ppm;
  if (sensor.co2Mean(&ppm) == E2_OK) Serial.println(ppm);
  delay(15000);            // the sensor measures every 15 s
}
```

| Call | Result |
|:---|:---|
| `co2Fast(&ppm)` | CO2 in ppm, follows quickly (measured value 3) |
| `co2Mean(&ppm)` | CO2 in ppm, averaged (measured value 4) |
| `status(&bits)` | bit 3 set: the last CO2 measurement failed |
| `group(&n)` | sensor type, 893 for an EE893 |
| `serialNumber(text)` | 16 characters |
| `firmware(&main, &sub)` | firmware version |
| `lastCO2Adjustment(&y, &m, &d)` | date of the last adjustment |
| `intervalTenths(&t)` | measuring interval in tenths of a second, 150 on delivery |
| `errorCode(&code)` | 1 supply low, 200/201 sensor counts low/high, 202 supply collapsed during the measurement |
| `readCustom(address, buffer, count)` | bytes from the custom memory |
| `writeCustom(address, value)` | writes the custom memory: changes the sensor for good |

Every call returns `E2_OK`, `E2_NO_ACK` (nobody answered), `E2_CHECKSUM`, `E2_TIMEOUT` (clock held low
for too long) or `E2_BUS_BUSY` (a line is stuck low).

## Examples

- `ReadCO2`: one sensor, both values every 15 s
- `Identify`: type, firmware, serial number, adjustment date, interval
- `ManySensors`: up to 20 EE893 on an Arduino Mega together with a Sensirion SCD41 and SCD30, one line
  per sensor and round for later evaluation

## Recording and evaluating

Two small tools for the `ManySensors` sketch, in `tools/`:

```bash
python3 tools/log_serial.py /dev/cu.usbmodem1101 messung.csv     # writes every line with the time of the PC
python3 tools/evaluate.py messung.csv --plots bilder             # table per sensor, spread, old against new
```

`log_serial.py` needs nothing but Python (macOS, Linux). `evaluate.py` needs numpy, and matplotlib for the plots.
It prints for every EE893 the mean, the deviation from the median of all EE893 and from each reference sensor,
the noise and the number of failed reads. Both were tested with a simulated recording of 20 sensors with known
errors, not with real data yet.

## Tests

`make -C extras/test` builds the library for the PC and runs it against a simulated sensor: start and stop,
addressing, ACK and NACK, checksum, a sensor that holds the clock low, custom memory, and 3000 random
values on three sensors sharing one clock line. The simulation was written from the same documents as the
library, so it cannot replace a run with real sensors.

## Sources

- E+E Elektronik, *Specification E2 Interface*, version 4.1
- E+E Elektronik, application note AN1611-1, *E2 Interface for EE871, EE892 and EE893*
- E+E Elektronik, data sheet EE893

## Licence

MIT, see `LICENSE`.
