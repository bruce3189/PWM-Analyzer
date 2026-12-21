#pragma once
#include <stdint.h>
enum { WAIT, SYNCING, LIVE, LOST, HOLD, INVALID };
enum { START = 1, STOP = 2, PAGE = 4, MODE = 8, CLEAR = 32 };
enum { STALE_MS = 2200, RISE = 1, DROP = 2 };
typedef struct {
    unsigned ms, state, page, cycles, period, high, shortest, longest, errors, losses, last, level,
        count, hz100, duty10, txerr, oled, heap, stack[3], tx, valid;
} Status;
typedef struct {
    Status s;
    unsigned rise, fall, phase, good, n, total, on, tracking;
} Monitor;
typedef struct {
    uint32_t magic, version;
    Status s;
    uint32_t end;
} Snapshot;
void advance(Monitor *, unsigned, unsigned);
void pulse(Monitor *, unsigned, unsigned, unsigned);
unsigned pack(uint8_t *, const Status *);
unsigned debounce(unsigned);
