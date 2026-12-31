// One EE893 on two digital pins: clock on pin 2, data on pin 3, supply 5 V.
// The sensor measures every 15 s by itself; this sketch reads both of its values.
#include <E2Bus.h>

E2Bus bus(2);              // clock line, 1000 Hz
E2Sensor sensor(bus, 3);   // data line

void setup() {
  Serial.begin(115200);
  bus.begin();
  sensor.begin();
  delay(10000);            // the first measurement is ready about 10 s after power-up
}

void loop() {
  uint16_t fast = 0, mean = 0;
  uint8_t status = 0;
  E2Result r = sensor.co2Fast(&fast);
  if (r == E2_OK) r = sensor.co2Mean(&mean);
  if (r == E2_OK) r = sensor.status(&status);
  if (r != E2_OK) {
    Serial.print("error ");            // 1 no answer, 2 checksum, 3 clock held low, 4 line stuck low
    Serial.println(r);
  } else {
    Serial.print("CO2 fast ");   Serial.print(fast);
    Serial.print(" ppm, mean "); Serial.print(mean);
    Serial.println((status & 0x08) ? " ppm, last measurement failed" : " ppm");
  }
  delay(15000);
}
