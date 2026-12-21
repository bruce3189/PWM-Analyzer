#include "signal.h"
volatile unsigned test_count, test_failed_line, test_done;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        test_count++;                                                                              \
        if (!(x) && !test_failed_line)                                                             \
            test_failed_line = __LINE__;                                                           \
    } while (0)
Monitor m;
unsigned char msg[98];

static void feed(unsigned t, unsigned p, unsigned h, unsigned n) {
    pulse(&m, t, 0, RISE);
    for (unsigned i = 0; i < n; i++) {
        pulse(&m, t + h, (i * p + h) / 1000, 0);
        t += p;
        pulse(&m, t, ((i + 1) * p) / 1000, RISE);
    }
}
int main(void) {
    unsigned periods[] = {500, 1000, 5000, 10000, 20000, 80000, 100000, 250000, 1000000, 2000000};
    for (unsigned i = 0; i < 10; i++) {
        unsigned p = periods[i];
        for (unsigned k = 1; k <= 9; k++) {
            m = (Monitor){0};
            feed(0xfffff000u, p, p * k / 10, 4);
            CHECK(m.s.state == LIVE && m.s.valid);
            CHECK(m.s.duty10 == k * 100 && m.s.period == p);
            CHECK(m.s.high == p * k / 10 && m.s.cycles == 4);
            CHECK(m.s.hz100 == (100000000 + p / 2) / p);
            CHECK(!m.s.errors && !m.s.losses);
        }
    }
    advance(&m, 10199, 0);
    CHECK(m.s.valid);
    advance(&m, 10200, 0);
    CHECK(m.s.state == LOST && m.s.losses == 1 && !m.s.valid);
    pulse(&m, 12345, 10201, RISE);
    CHECK(!m.s.valid && m.s.state == SYNCING);
    pulse(&m, 12500, 10202, RISE);
    CHECK(m.s.state == INVALID);
    pulse(&m, 13000, 10203, DROP);
    CHECK(m.s.errors == 2);
    m = (Monitor){0};
    feed(10, 10000, 2500, 2);
    CHECK(!m.s.valid);
    pulse(&m, 22510, 22, 0);
    pulse(&m, 30010, 30, RISE);
    CHECK(m.s.valid && m.s.duty10 == 250);
    advance(&m, 31, STOP);
    advance(&m, 4000, PAGE);
    CHECK(m.s.state == HOLD && m.s.page == 1 && m.s.valid);
    advance(&m, 4001, PAGE);
    CHECK(m.s.page == 2);
    advance(&m, 4002, START | PAGE | CLEAR);
    CHECK(!m.s.page && !m.s.valid && !m.s.cycles);
    m = (Monitor){0};
    feed(0, 499, 200, 4);
    CHECK(m.s.errors && !m.s.valid);
    m = (Monitor){0};
    feed(0, 500, 9, 4);
    CHECK(m.s.errors && !m.s.valid);
    m = (Monitor){0};
    feed(0, 500, 491, 4);
    CHECK(m.s.errors && !m.s.valid);
    m = (Monitor){0};
    feed(0, 500, 10, 4);
    CHECK(!m.s.errors && m.s.valid);
    m = (Monitor){0};
    feed(0, 2000001, 1000000, 4);
    CHECK(m.s.errors && !m.s.valid);
    m = (Monitor){0};
    feed(0, 10000, 2500, 3);
    m.s.last = 0xffffffce;
    advance(&m, 2150, 0);
    CHECK(m.s.state == LOST);
    for (unsigned i = 0; i < 19; i++)
        debounce(PAGE);
    CHECK(debounce(PAGE) == PAGE);
    for (unsigned i = 0; i < 1518; i++)
        debounce(MODE);
    CHECK(debounce(MODE) == CLEAR);
    CHECK(pack(msg, &m.s) == 98);
    test_done = 0x600d;
    __asm volatile("bkpt #0");
    for (;;) {
    }
}
void SystemInit(void) {}
