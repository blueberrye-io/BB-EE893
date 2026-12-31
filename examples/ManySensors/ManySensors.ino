// Up to 20 EE893 side by side on an Arduino Mega, with a Sensirion SCD41 and SCD30 for comparison.
// Output: one line per sensor and round, separated by semicolons, for a spreadsheet or the scripts in tools/.
//
// EE893: all clock pins together on pin 2, data pins on 22, 23, 24, ... (one each), supply 5 V.
// SCD41 and SCD30 (breakout boards): hardware I2C on pins 20 (SDA) and 21 (SCL).
// Do not power 20 sensors from the Arduino: each draws 120 mA for 0.35 s while measuring.
#include <E2Bus.h>
#include <Wire.h>

const uint8_t COUNT = 20;                 // number of EE893
const uint8_t FIRST_DATA_PIN = 22;
const unsigned long ROUND_MS = 15000;     // the sensors measure every 15 s
const bool USE_SCD41 = true, USE_SCD30 = true;

E2Bus bus(2);
E2Sensor *sensor[COUNT];

// ---- Sensirion: every 16-bit word is followed by a checksum
uint8_t crc8(const uint8_t *data, uint8_t count) {
  uint8_t crc = 0xFF;
  for (uint8_t i = 0; i < count; i++) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; bit++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
  }
  return crc;
}

bool command(uint8_t address, uint16_t code, bool withArgument = false, uint16_t argument = 0) {
  Wire.beginTransmission(address);
  Wire.write(code >> 8);
  Wire.write(code & 0xFF);
  if (withArgument) {
    uint8_t a[2] = {(uint8_t)(argument >> 8), (uint8_t)(argument & 0xFF)};
    Wire.write(a[0]);
    Wire.write(a[1]);
    Wire.write(crc8(a, 2));
  }
  return Wire.endTransmission() == 0;
}

bool words(uint8_t address, uint16_t *out, uint8_t count) {      // read count words, check each
  if (Wire.requestFrom(address, (uint8_t)(3 * count)) != 3 * count) return false;
  bool good = true;
  for (uint8_t i = 0; i < count; i++) {
    uint8_t b[3] = {(uint8_t)Wire.read(), (uint8_t)Wire.read(), (uint8_t)Wire.read()};
    if (crc8(b, 2) != b[2]) good = false;
    out[i] = (uint16_t)(b[0] << 8) | b[1];
  }
  return good;
}

float asFloat(uint16_t high, uint16_t low) {
  uint32_t raw = ((uint32_t)high << 16) | low;
  float f;
  memcpy(&f, &raw, 4);
  return f;
}

void startScd41() {
  command(0x62, 0x3F86);                  // stop, in case it was running
  delay(500);
  command(0x62, 0x2416, true, 0);         // automatic self-calibration off: we want the factory calibration
  delay(5);
  command(0x62, 0x21B1);                  // measure every 5 s
}

void startScd30() {
  command(0x61, 0x5306, true, 0);         // automatic self-calibration off
  delay(5);
  command(0x61, 0x4600, true, 5);         // one value every 5 s
  delay(5);
  command(0x61, 0x0010, true, 0);         // continuous measurement, no pressure given
}

void printScd41(unsigned long now) {
  uint16_t w[3];
  Serial.print("S41;"); Serial.print(now);
  if (command(0x62, 0xEC05) && (delay(2), words(0x62, w, 3))) {
    Serial.print(";"); Serial.print(w[0]);
    Serial.print(";"); Serial.print(-45.0 + 175.0 * w[1] / 65535.0, 2);
    Serial.print(";"); Serial.println(100.0 * w[2] / 65535.0, 1);
  } else Serial.println(";;;");
}

void printScd30(unsigned long now) {
  uint16_t w[6];
  Serial.print("S30;"); Serial.print(now);
  if (command(0x61, 0x0300) && (delay(4), words(0x61, w, 6))) {
    Serial.print(";"); Serial.print(asFloat(w[0], w[1]), 1);
    Serial.print(";"); Serial.print(asFloat(w[2], w[3]), 2);
    Serial.print(";"); Serial.println(asFloat(w[4], w[5]), 1);
  } else Serial.println(";;;");
}

void setup() {
  Serial.begin(115200);
  bus.begin();
  for (uint8_t i = 0; i < COUNT; i++) {
    sensor[i] = new E2Sensor(bus, FIRST_DATA_PIN + i);
    sensor[i]->begin();
  }
  Wire.begin();
  if (USE_SCD41) startScd41();
  if (USE_SCD30) startScd30();
  delay(10000);                           // first values are ready about 10 s after power-up

  Serial.println("ID;number;pin;serial;firmware;adjusted;interval_s;error_code");
  for (uint8_t i = 0; i < COUNT; i++) {
    char serial[17] = "";
    uint8_t fwMain = 0, fwSub = 0, year = 0, month = 0, day = 0, error = 0;
    uint16_t interval = 0;
    Serial.print("ID;"); Serial.print(i + 1); Serial.print(";"); Serial.print(FIRST_DATA_PIN + i); Serial.print(";");
    if (sensor[i]->serialNumber(serial) != E2_OK) {
      Serial.println("no answer");
      continue;
    }
    sensor[i]->firmware(&fwMain, &fwSub);
    sensor[i]->lastCO2Adjustment(&year, &month, &day);
    sensor[i]->intervalTenths(&interval);
    sensor[i]->errorCode(&error);
    Serial.print(serial);  Serial.print(";");
    Serial.print(fwMain);  Serial.print("."); Serial.print(fwSub); Serial.print(";20");
    Serial.print(year);    Serial.print("-"); Serial.print(month); Serial.print("-"); Serial.print(day); Serial.print(";");
    Serial.print(interval / 10.0, 1); Serial.print(";");
    Serial.println(error);
  }
  Serial.println("D;ms;number;fast_ppm;mean_ppm;status;result");
  Serial.println("S41;ms;co2_ppm;temperature_C;humidity_percent");
  Serial.println("S30;ms;co2_ppm;temperature_C;humidity_percent");
}

void loop() {
  unsigned long begun = millis();
  for (uint8_t i = 0; i < COUNT; i++) {
    uint16_t fast = 0, mean = 0;
    uint8_t status = 0;
    E2Result r = sensor[i]->co2Fast(&fast);
    if (r == E2_OK) r = sensor[i]->co2Mean(&mean);
    if (r == E2_OK) r = sensor[i]->status(&status);
    Serial.print("D;");  Serial.print(millis()); Serial.print(";"); Serial.print(i + 1); Serial.print(";");
    Serial.print(fast);  Serial.print(";");      Serial.print(mean); Serial.print(";");
    Serial.print(status); Serial.print(";");     Serial.println(r);
  }
  if (USE_SCD41) printScd41(millis());
  if (USE_SCD30) printScd30(millis());
  while (millis() - begun < ROUND_MS) delay(10);
}
