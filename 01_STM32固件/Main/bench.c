#include "signal.h"
// 1 kHz key scan. Only MODE has a long press, clears counters.
unsigned debounce(unsigned raw) {
    static unsigned stable, age[4], held;
    unsigned events = 0;
    for (unsigned i = 0; i < 4; i++) {
        unsigned bit = 1u << i;
        if (!((stable ^ raw) & bit))
            age[i] = 0;
        else if (++age[i] >= 20) {
            age[i] = 0;
            stable ^= bit;
            if (bit == MODE) {
                if (!(stable & MODE) && held < 1500)
                    events |= MODE;
                held = 0;
            } else if (stable & bit)
                events |= bit;
        }
    }
    if ((stable & MODE) && held < 1500 && ++held == 1500)
        events |= CLEAR;
    return events;
}
