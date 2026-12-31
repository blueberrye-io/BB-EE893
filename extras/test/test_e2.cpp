// Tests the E2 master against a simulated sensor that follows the E2 specification 4.1 of E+E Elektronik:
// start and stop, control byte with address, ACK and NACK, checksum, clock low extension, custom memory.
//   make -C extras/test
#include "Arduino.h"
#include "../../src/E2Bus.h"
#include <cstdio>
#include <vector>

// ---------------------------------------------------------------- pins and time
static unsigned long long now_us = 0;
struct Pin { bool masterLow = false; bool masterDrivesHigh = false; };
static Pin pins[64];
struct Sim;
static std::vector<Sim *> sensors;
static const uint8_t SCL = 2;
static unsigned long long sclRise[4000];
static int sclRises = 0;
static bool lineLow(uint8_t pin);
static void changed();

void delayMicroseconds(unsigned int us) { now_us += us; changed(); }
void delay(unsigned long ms) { now_us += 1000ULL * ms; changed(); }
unsigned long micros() { return (unsigned long)now_us; }
unsigned long millis() { return (unsigned long)(now_us / 1000); }
static uint8_t modeOf[64], levelOf[64];
static void apply(uint8_t pin) {
  pins[pin].masterLow = modeOf[pin] == OUTPUT && levelOf[pin] == LOW;
  pins[pin].masterDrivesHigh = modeOf[pin] == OUTPUT && levelOf[pin] == HIGH;   // forbidden on an open-drain bus
  changed();
}
void pinMode(uint8_t pin, uint8_t mode) { modeOf[pin] = mode == OUTPUT ? OUTPUT : INPUT; if (mode == INPUT_PULLUP) levelOf[pin] = HIGH; apply(pin); }
void digitalWrite(uint8_t pin, uint8_t level) { levelOf[pin] = level; apply(pin); }
int digitalRead(uint8_t pin) { now_us += 4; return lineLow(pin) ? LOW : HIGH; }

// ---------------------------------------------------------------- simulated sensor
struct Sim {
  uint8_t sda, address = 0;
  uint16_t fast = 0, mean = 0, group = 893;
  uint8_t status = 0, custom[256], pointer = 0;
  unsigned stretchUs = 0;        // hold the clock low this long after each byte
  bool corrupt = false;          // send a wrong checksum
  bool present = true;
  // bus state
  bool sdaLow = false, sclLow = false;
  bool prevScl = true, prevSda = true, active = false;
  enum { RX, RX_ACK, TX, TX_ACK } state = RX;
  int bits = 0, byteNo = 0;
  uint8_t shift = 0, control = 0, bytes[4] = {0, 0, 0, 0}, out = 0, data = 0, latchedHigh = 0;
  bool masterAck = false;
  unsigned long long holdUntil = 0;
  int forbidden = 0;

  explicit Sim(uint8_t pin) : sda(pin) { memset(custom, 0, sizeof custom); }

  uint8_t answer(uint8_t command) {
    switch (command) {
      case 0x1: return group & 0xFF;
      case 0x2: return 0x09;
      case 0x3: return 0x08;
      case 0x4: return group >> 8;
      case 0x5: return custom[pointer++];
      case 0x7: return status;
      case 0xC: latchedHigh = fast >> 8; return fast & 0xFF;
      case 0xD: return latchedHigh;
      case 0xE: latchedHigh = mean >> 8; return mean & 0xFF;
      case 0xF: return latchedHigh;
      default: return 0;
    }
  }

  void put() { sdaLow = !(out & 0x80); out = (uint8_t)(out << 1); }
  void hold() { if (stretchUs) { sclLow = true; holdUntil = now_us + stretchUs; } }

  void step(bool scl, bool sdaLevel) {
    if (!present) return;
    if (holdUntil && now_us >= holdUntil) { sclLow = false; holdUntil = 0; }
    if (scl && prevScl && prevSda && !sdaLevel) {                    // start
      active = true; state = RX; bits = 0; byteNo = 0; shift = 0; sdaLow = false;
    } else if (scl && prevScl && !prevSda && sdaLevel) {             // stop
      active = false; sdaLow = false;
    } else if (active && scl && !prevScl) {                          // rising clock: the level counts now
      if (state == RX) { shift = (uint8_t)(shift << 1) | (sdaLevel ? 1 : 0); bits++; }
      else if (state == TX_ACK) masterAck = !sdaLevel;
    } else if (active && !scl && prevScl) {                          // falling clock: prepare the next bit
      if (state == RX && bits == 8) {                                // a byte from the master is complete
        bits = 0; bytes[byteNo] = shift;
        bool mine = true;
        if (byteNo == 0) {
          control = shift;
          mine = ((control >> 1) & 7) == address;
          if (mine && (control & 1)) data = answer(control >> 4);
        } else if (byteNo == 3 && bytes[3] == (uint8_t)(bytes[0] + bytes[1] + bytes[2])) {
          if ((control >> 4) == 0x5) pointer = bytes[2];
          if ((control >> 4) == 0x1) custom[bytes[1]] = bytes[2];
        }
        byteNo++;
        if (mine) { sdaLow = true; state = RX_ACK; } else active = false;
      } else if (state == RX_ACK) {                                  // our ACK is over
        sdaLow = false; hold();
        if (byteNo == 1 && (control & 1)) { state = TX; out = data; bits = 0; put(); } else state = RX;
      } else if (state == TX) {                                      // one of our data bits is over
        if (++bits == 8) { sdaLow = false; state = TX_ACK; } else put();
      } else if (state == TX_ACK) {                                  // the master has answered
        hold();
        if (masterAck) { state = TX; out = corrupt ? (uint8_t)0x55 : (uint8_t)(control + data); bits = 0; put(); }
        else active = false;
      }
    }
    prevScl = scl; prevSda = sdaLevel;
  }
};

static bool lineLow(uint8_t pin) {
  if (pins[pin].masterLow) return true;
  for (Sim *s : sensors) if ((pin == s->sda && s->sdaLow) || (pin == SCL && s->sclLow)) return true;
  return false;
}
static bool busy = false, lastScl = true;
static void changed() {
  if (busy) return;
  busy = true;
  for (int round = 0; round < 3; round++)
    for (Sim *s : sensors) {
      if (pins[s->sda].masterDrivesHigh || pins[SCL].masterDrivesHigh) s->forbidden++;
      s->step(!lineLow(SCL), !lineLow(s->sda));
    }
  bool scl = !lineLow(SCL);
  if (scl && !lastScl && sclRises < 4000) sclRise[sclRises++] = now_us;
  lastScl = scl;
  busy = false;
}

// ---------------------------------------------------------------- tests
static int failed = 0, passed = 0;
#define CHECK(c) do { if (c) passed++; else { failed++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
  E2Bus bus(SCL, 1000);
  Sim a(3), b(4), c(5);
  sensors = {&a, &b, &c};
  a.fast = 421; a.mean = 419; b.fast = 1873; b.mean = 1850; c.fast = 0xFFFE; c.mean = 2000;
  memcpy(a.custom + 0xA0, "1524000012345678", 16); a.custom[0] = 1; a.custom[1] = 12; a.custom[0xC6] = 150; a.custom[0xC7] = 0;
  a.custom[0x8C] = 15; a.custom[0x8D] = 6; a.custom[0x8E] = 23; a.custom[0xC1] = 202;
  E2Sensor sa(bus, 3), sb(bus, 4), sc(bus, 5), nobody(bus, 6), wrong(bus, 3, 2);
  bus.begin(); sa.begin(); sb.begin(); sc.begin(); nobody.begin();

  uint16_t v = 0; uint8_t x = 0, y = 0, z = 0;
  // three sensors with the same address on one clock line, each on its own data line
  CHECK(sa.co2Fast(&v) == E2_OK && v == 421);
  CHECK(sa.co2Mean(&v) == E2_OK && v == 419);
  CHECK(sb.co2Fast(&v) == E2_OK && v == 1873);
  CHECK(sb.co2Mean(&v) == E2_OK && v == 1850);
  CHECK(sc.co2Fast(&v) == E2_OK && v == 0xFFFE);
  CHECK(sa.group(&v) == E2_OK && v == 893);
  CHECK(sa.subgroup(&x) == E2_OK && x == 0x09);
  CHECK(sa.available(&x) == E2_OK && x == 0x08);
  a.status = 0x08;
  CHECK(sa.status(&x) == E2_OK && x == 0x08);
  // clock frequency as seen on the line
  {
    int from = sclRises; sa.co2Fast(&v);
    double period = double(sclRise[sclRises - 3] - sclRise[from + 2]) / (sclRises - 3 - from - 2);
    printf("clock %.0f Hz\n", 1e6 / period);
    CHECK(1e6 / period >= 500 && 1e6 / period <= 5000);
  }
  // errors
  CHECK(nobody.co2Fast(&v) == E2_NO_ACK);
  CHECK(wrong.co2Fast(&v) == E2_NO_ACK);                 // sensor has address 0, asked for address 2
  a.address = 2;
  CHECK(wrong.co2Fast(&v) == E2_OK && v == 421);         // now it answers to 2 and no longer to 0
  CHECK(sa.co2Fast(&v) == E2_NO_ACK);
  a.address = 0;
  b.corrupt = true;
  CHECK(sb.co2Fast(&v) == E2_CHECKSUM);
  b.corrupt = false;
  CHECK(sb.co2Fast(&v) == E2_OK && v == 1873);
  // clock low extension: 25 ms is allowed, a sensor that never lets go is reported
  c.stretchUs = 25000;
  CHECK(sc.co2Mean(&v) == E2_OK && v == 2000);
  c.stretchUs = 90000;
  CHECK(sc.co2Mean(&v) == E2_TIMEOUT);
  c.stretchUs = 0; delay(200);
  CHECK(sc.co2Mean(&v) == E2_OK && v == 2000);
  // a data line stuck low
  pinMode(7, OUTPUT); digitalWrite(7, LOW);
  { Sim stuck(8); stuck.present = false; stuck.sdaLow = true; sensors.push_back(&stuck); E2Sensor s8(bus, 8); CHECK(s8.co2Fast(&v) == E2_BUS_BUSY); sensors.pop_back(); }
  // custom memory
  char text[17];
  CHECK(sa.serialNumber(text) == E2_OK && strcmp(text, "1524000012345678") == 0);
  CHECK(sa.firmware(&x, &y) == E2_OK && x == 1 && y == 12);
  CHECK(sa.intervalTenths(&v) == E2_OK && v == 150);
  CHECK(sa.lastCO2Adjustment(&x, &y, &z) == E2_OK && x == 15 && y == 6 && z == 23);
  CHECK(sa.errorCode(&x) == E2_OK && x == 202);
  CHECK(sa.writeCustom(0xC6, 200) == E2_OK && a.custom[0xC6] == 200);
  CHECK(sa.intervalTenths(&v) == E2_OK && v == 200);
  // every value, many times, on all three
  int wrongValues = 0;
  for (int i = 0; i < 3000; i++) {
    Sim *s = sensors[i % 3]; E2Sensor *e = (i % 3 == 0) ? &sa : (i % 3 == 1) ? &sb : &sc;
    s->fast = (uint16_t)(i * 7919u); s->mean = (uint16_t)(i * 104729u); s->stretchUs = (i % 5 == 0) ? 20000 : 0;
    uint16_t f = 0, m = 0;
    if (e->co2Fast(&f) != E2_OK || e->co2Mean(&m) != E2_OK || f != s->fast || m != s->mean) wrongValues++;
  }
  CHECK(wrongValues == 0);
  CHECK(a.forbidden + b.forbidden + c.forbidden == 0);   // the master never drove a line high
  printf("%d checks passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
