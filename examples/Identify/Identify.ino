// Prints what an E2 sensor says about itself: type, firmware, serial number, last adjustment, interval.
// Clock on pin 2, data on pin 3, supply 5 V.
#include <E2Bus.h>

E2Bus bus(2);
E2Sensor sensor(bus, 3);

void setup() {
  Serial.begin(115200);
  bus.begin();
  sensor.begin();
  delay(6000);

  uint16_t group = 0, interval = 0;
  uint8_t sub = 0, fwMain = 0, fwSub = 0, year = 0, month = 0, day = 0, error = 0;
  char serial[17];
  E2Result r = sensor.group(&group);
  if (r != E2_OK) {
    Serial.print("no sensor found, error ");
    Serial.println(r);
    return;
  }
  sensor.subgroup(&sub);
  sensor.firmware(&fwMain, &fwSub);
  sensor.serialNumber(serial);
  sensor.lastCO2Adjustment(&year, &month, &day);
  sensor.intervalTenths(&interval);
  sensor.errorCode(&error);
  Serial.print("type EE");            Serial.println(group);
  Serial.print("subgroup 0x");        Serial.println(sub, HEX);
  Serial.print("firmware ");          Serial.print(fwMain); Serial.print("."); Serial.println(fwSub);
  Serial.print("serial number ");     Serial.println(serial);
  Serial.print("last CO2 adjustment 20"); Serial.print(year); Serial.print("-"); Serial.print(month); Serial.print("-"); Serial.println(day);
  Serial.print("measuring interval ");    Serial.print(interval / 10.0, 1); Serial.println(" s");
  Serial.print("error code ");        Serial.println(error);
}

void loop() {}
