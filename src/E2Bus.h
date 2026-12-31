// E2 interface master on two ordinary digital pins.
//
// E2 is the two-wire interface of E+E Elektronik sensors (EE893, EE892, EE871, EE03, EE07, ...). It looks
// like I2C but runs at 500 to 5000 Hz, has its own addressing and ends every transfer with a checksum.
// The clock is made here, so no hardware I2C is needed. Several sensors that all have address 0 can share
// the clock line if each gets a data line of its own.
//
// Bus high level must be 3.6 to 5.2 V: use a board with 5 V logic. The pull-ups built into the
// microcontroller (20 to 50 kOhm on an AVR) are inside the allowed 4.7 to 100 kOhm.
#ifndef E2BUS_H
#define E2BUS_H

#include <Arduino.h>

enum E2Result : uint8_t {
  E2_OK = 0,
  E2_NO_ACK = 1,      // nobody answered: wiring, supply, address
  E2_CHECKSUM = 2,    // answer arrived damaged
  E2_TIMEOUT = 3,     // clock line held low for too long
  E2_BUS_BUSY = 4     // a line is low although nobody should be talking
};

class E2Bus {
 public:
  // clockHz: 500 to 5000. internalPullups: false if there are resistors on the lines.
  explicit E2Bus(uint8_t sclPin, unsigned int clockHz = 1000, bool internalPullups = true);
  void begin();
  E2Result read(uint8_t sdaPin, uint8_t control, uint8_t *value);
  E2Result write(uint8_t sdaPin, uint8_t control, uint8_t address, uint8_t data);
  void attach(uint8_t sdaPin);            // put a data line into its idle state

 private:
  uint8_t _scl;
  unsigned int _half;                     // half a clock period in microseconds
  bool _pullups;
  void release(uint8_t pin);
  void low(uint8_t pin);
  bool clockHigh();
  void start(uint8_t sda);
  void stop(uint8_t sda);
  bool sendByte(uint8_t sda, uint8_t value, bool *acked);
  bool receiveByte(uint8_t sda, uint8_t *value, bool ack);
};

class E2Sensor {
 public:
  E2Sensor(E2Bus &bus, uint8_t sdaPin, uint8_t address = 0);
  void begin();

  // Measured values. An EE893 delivers CO2 in ppm: value 3 follows quickly, value 4 is averaged.
  E2Result value(uint8_t number, uint16_t *result);          // number 1 to 4
  E2Result co2Fast(uint16_t *ppm) { return value(3, ppm); }
  E2Result co2Mean(uint16_t *ppm) { return value(4, ppm); }
  // Bit 3 set: the last CO2 measurement failed. With a measuring interval above 15 s, reading the
  // status also starts a measurement.
  E2Result status(uint8_t *bits);

  // Identification
  E2Result group(uint16_t *number);                           // 893 for an EE893
  E2Result subgroup(uint8_t *value);
  E2Result available(uint8_t *bits);

  // Custom memory: firmware, serial number, adjustment, measuring interval
  E2Result readCustom(uint8_t address, uint8_t *buffer, uint8_t count);
  E2Result writeCustom(uint8_t address, uint8_t value);       // changes the sensor for good, use with care
  E2Result firmware(uint8_t *mainVersion, uint8_t *subVersion);
  E2Result serialNumber(char *text17);                        // 16 characters and the closing zero
  E2Result intervalTenths(uint16_t *tenthsOfSeconds);         // 150 = 15 s
  E2Result errorCode(uint8_t *code);
  E2Result lastCO2Adjustment(uint8_t *year, uint8_t *month, uint8_t *day);

  E2Result readByte(uint8_t command, uint8_t *result);        // command 0x1 to 0xF, upper half of the control byte

 private:
  E2Bus &_bus;
  uint8_t _sda, _address;
};

#endif
