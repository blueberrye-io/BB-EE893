#include "E2Bus.h"

// The slave may hold the clock low for up to 25 ms after a bit, a whole byte may take 35 ms.
static const unsigned long STRETCH_LIMIT_US = 40000UL;

E2Bus::E2Bus(uint8_t sclPin, unsigned int clockHz, bool internalPullups)
    : _scl(sclPin), _pullups(internalPullups) {
  if (clockHz < 500) clockHz = 500;
  if (clockHz > 5000) clockHz = 5000;
  _half = (unsigned int)(500000UL / clockHz);
}

void E2Bus::begin() { release(_scl); }

void E2Bus::attach(uint8_t sdaPin) { release(sdaPin); }

// Open drain: a line is either left to its pull-up or pulled low, never driven high.
void E2Bus::release(uint8_t pin) { pinMode(pin, _pullups ? INPUT_PULLUP : INPUT); }

void E2Bus::low(uint8_t pin) {
  digitalWrite(pin, LOW);       // first, so that the pin never drives high in between
  pinMode(pin, OUTPUT);
}

bool E2Bus::clockHigh() {
  release(_scl);
  unsigned long begun = micros();
  while (digitalRead(_scl) == LOW) {                 // the sensor is still busy
    if (micros() - begun > STRETCH_LIMIT_US) return false;
    delayMicroseconds(50);
  }
  delayMicroseconds(_half);
  return true;
}

void E2Bus::start(uint8_t sda) {
  low(sda);                      // data falls while the clock is high
  delayMicroseconds(_half);
  low(_scl);
}

void E2Bus::stop(uint8_t sda) {
  low(sda);
  delayMicroseconds(_half);
  clockHigh();
  release(sda);                  // data rises while the clock is high
  delayMicroseconds(_half);
}

bool E2Bus::sendByte(uint8_t sda, uint8_t value, bool *acked) {
  for (uint8_t bit = 0; bit < 8; bit++) {
    if (value & 0x80) release(sda); else low(sda);
    value <<= 1;
    delayMicroseconds(_half);
    if (!clockHigh()) return false;
    low(_scl);
  }
  release(sda);                  // ninth bit: the receiver answers
  delayMicroseconds(_half);
  if (!clockHigh()) return false;
  *acked = digitalRead(sda) == LOW;
  low(_scl);
  return true;
}

bool E2Bus::receiveByte(uint8_t sda, uint8_t *value, bool ack) {
  uint8_t result = 0;
  release(sda);
  for (uint8_t bit = 0; bit < 8; bit++) {
    delayMicroseconds(_half);
    if (!clockHigh()) return false;
    result = (uint8_t)(result << 1) | (digitalRead(sda) == HIGH ? 1 : 0);
    low(_scl);
  }
  if (ack) low(sda); else release(sda);
  delayMicroseconds(_half);
  if (!clockHigh()) return false;
  low(_scl);
  release(sda);
  *value = result;
  return true;
}

E2Result E2Bus::read(uint8_t sdaPin, uint8_t control, uint8_t *value) {
  uint8_t data = 0, sum = 0;
  bool acked = false;
  release(sdaPin);
  release(_scl);
  delayMicroseconds(_half);
  if (digitalRead(sdaPin) == LOW || digitalRead(_scl) == LOW) return E2_BUS_BUSY;
  start(sdaPin);
  bool alive = sendByte(sdaPin, control | 0x01, &acked);
  if (alive && !acked) {
    stop(sdaPin);
    return E2_NO_ACK;
  }
  alive = alive && receiveByte(sdaPin, &data, true) && receiveByte(sdaPin, &sum, false);
  stop(sdaPin);
  if (!alive) return E2_TIMEOUT;
  if (sum != (uint8_t)((control | 0x01) + data)) return E2_CHECKSUM;
  *value = data;
  return E2_OK;
}

E2Result E2Bus::write(uint8_t sdaPin, uint8_t control, uint8_t address, uint8_t data) {
  bool acked = false;
  control &= 0xFE;
  const uint8_t bytes[4] = {control, address, data, (uint8_t)(control + address + data)};
  release(sdaPin);
  release(_scl);
  delayMicroseconds(_half);
  if (digitalRead(sdaPin) == LOW || digitalRead(_scl) == LOW) return E2_BUS_BUSY;
  start(sdaPin);
  for (uint8_t i = 0; i < 4; i++) {
    if (!sendByte(sdaPin, bytes[i], &acked)) {
      stop(sdaPin);
      return E2_TIMEOUT;
    }
    if (!acked) {
      stop(sdaPin);
      return E2_NO_ACK;
    }
  }
  stop(sdaPin);
  return E2_OK;
}

E2Sensor::E2Sensor(E2Bus &bus, uint8_t sdaPin, uint8_t address)
    : _bus(bus), _sda(sdaPin), _address(address & 0x07) {}

void E2Sensor::begin() { _bus.attach(_sda); }

E2Result E2Sensor::readByte(uint8_t command, uint8_t *result) {
  return _bus.read(_sda, (uint8_t)((command << 4) | (_address << 1) | 1), result);
}

E2Result E2Sensor::value(uint8_t number, uint16_t *result) {
  if (number < 1 || number > 4) return E2_NO_ACK;
  uint8_t command = (uint8_t)(0x8 + 2 * (number - 1)), lowByte = 0, highByte = 0;
  E2Result r = readByte(command, &lowByte);          // low byte first: the sensor then holds the high byte
  if (r != E2_OK) return r;
  r = readByte(command + 1, &highByte);
  if (r != E2_OK) return r;
  *result = (uint16_t)(highByte << 8) | lowByte;
  return E2_OK;
}

E2Result E2Sensor::status(uint8_t *bits) { return readByte(0x7, bits); }

E2Result E2Sensor::group(uint16_t *number) {
  uint8_t lowByte = 0, highByte = 0;
  E2Result r = readByte(0x1, &lowByte);
  if (r != E2_OK) return r;
  r = readByte(0x4, &highByte);
  if (r != E2_OK) return r;
  *number = (uint16_t)(highByte << 8) | lowByte;
  return E2_OK;
}

E2Result E2Sensor::subgroup(uint8_t *value) { return readByte(0x2, value); }

E2Result E2Sensor::available(uint8_t *bits) { return readByte(0x3, bits); }

E2Result E2Sensor::readCustom(uint8_t address, uint8_t *buffer, uint8_t count) {
  // set the pointer (high byte 0, low byte = address), then read; it moves on by itself
  E2Result r = _bus.write(_sda, (uint8_t)(0x50 | (_address << 1)), 0x00, address);
  for (uint8_t i = 0; r == E2_OK && i < count; i++) r = readByte(0x5, &buffer[i]);
  return r;
}

E2Result E2Sensor::writeCustom(uint8_t address, uint8_t value) {
  E2Result r = _bus.write(_sda, (uint8_t)(0x10 | (_address << 1)), address, value);
  delay(300);                    // the sensor writes its flash and does not answer meanwhile
  return r;
}

E2Result E2Sensor::firmware(uint8_t *mainVersion, uint8_t *subVersion) {
  uint8_t b[2] = {0, 0};
  E2Result r = readCustom(0x00, b, 2);
  *mainVersion = b[0];
  *subVersion = b[1];
  return r;
}

E2Result E2Sensor::serialNumber(char *text17) {
  E2Result r = readCustom(0xA0, (uint8_t *)text17, 16);
  text17[16] = 0;
  for (uint8_t i = 0; i < 16; i++)
    if (text17[i] != 0 && (text17[i] < 32 || text17[i] > 126)) text17[i] = '?';
  return r;
}

E2Result E2Sensor::intervalTenths(uint16_t *tenthsOfSeconds) {
  uint8_t b[2] = {0, 0};
  E2Result r = readCustom(0xC6, b, 2);
  *tenthsOfSeconds = (uint16_t)(b[1] << 8) | b[0];
  return r;
}

E2Result E2Sensor::errorCode(uint8_t *code) { return readCustom(0xC1, code, 1); }

E2Result E2Sensor::lastCO2Adjustment(uint8_t *year, uint8_t *month, uint8_t *day) {
  uint8_t b[3] = {0, 0, 0};
  E2Result r = readCustom(0x8C, b, 3);
  *year = b[0];
  *month = b[1];
  *day = b[2];
  return r;
}
