// Stand-in for the Arduino core, for tests on a PC: pins, time, and a simulated E2 sensor on each data line.
#ifndef ARDUINO_H
#define ARDUINO_H
#include <cstdint>
#include <cstring>

enum { LOW = 0, HIGH = 1, INPUT = 0, OUTPUT = 1, INPUT_PULLUP = 2 };
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t level);
int digitalRead(uint8_t pin);
void delayMicroseconds(unsigned int us);
void delay(unsigned long ms);
unsigned long micros();
unsigned long millis();
#endif
