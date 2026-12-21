#include "signal.h"
// 一个完整周期需要上升、下降、再次上升。出错后禁止拼接前后两段数据。
static void reset(Monitor *m, unsigned state) {
    m->phase = m->good = m->total = m->on = m->n = 0;
    m->s.valid = m->s.period = m->s.high = m->s.hz100 = m->s.duty10 = m->s.count = 0;
    m->s.state = state;
}
static void expire(Monitor *m, unsigned now) {
    if (m->tracking && now - m->s.last >= STALE_MS) {
        if (m->good >= 3)
            m->s.losses++;
        m->tracking = 0;
        reset(m, LOST);
    }
}
void advance(Monitor *m, unsigned now, unsigned keys) {
    Status *s = &m->s;
    s->ms = now;
    if (keys & PAGE)
        s->page = (s->page + 1) % 3;
    if (keys & CLEAR)
        s->cycles = s->shortest = s->longest = s->errors = s->losses = 0;
    if (keys & STOP)
        s->state = HOLD;
    else if ((keys & START) && s->state == HOLD) {
        m->tracking = 0;
        reset(m, WAIT);
    }
    if (s->state != HOLD)
        expire(m, now);
}
void pulse(Monitor *m, unsigned t, unsigned ms, unsigned flags) {
    Status *s = &m->s;
    if (s->state == HOLD)
        return;
    expire(m, ms);
    s->last = ms;
    m->tracking = 1;
    unsigned up = flags & RISE;
    if ((flags & DROP) || (m->phase == 1 && up) || (m->phase == 2 && !up)) {
        s->errors++;
        reset(m, INVALID);
        if (flags & DROP)
            return;
    }
    if (!m->phase) {
        if (up) {
            m->rise = t;
            m->phase = 1;
            if (s->state != INVALID)
                s->state = SYNCING;
        }
        return;
    }
    if (!up) {
        m->fall = t;
        m->phase = 2;
        return;
    }
    // 无符号差值允许跨 32 位时间戳回绕。限幅为算法边界，不代表校准量程。
    unsigned p = t - m->rise, h = m->fall - m->rise;
    m->rise = t;
    m->phase = 1;
    if (p < 500 || p > 2000000 || h < 10 || h >= p || p - h < 10) {
        s->errors++;
        reset(m, INVALID);
        m->phase = 1;
        return;
    }
    s->cycles++;
    if (!s->shortest || p < s->shortest)
        s->shortest = p;
    if (p > s->longest)
        s->longest = p;
    m->total += p;
    m->on += h;
    m->n++;
    if (m->good < 3)
        m->good++;
    // 先确认三个周期，再按约 100 ms 更新。低频输入每周期更新。
    if (m->good == 3 && (!s->valid || m->total >= 100000)) {
        s->period = (m->total + m->n / 2) / m->n;
        s->high = (m->on + m->n / 2) / m->n;
        s->hz100 = (unsigned)((100000000ULL * m->n + m->total / 2) / m->total);
        s->duty10 = (unsigned)((1000ULL * m->on + m->total / 2) / m->total);
        s->count = m->n;
        s->state = LIVE;
        s->valid = 1;
        m->total = m->on = m->n = 0;
    }
}
// DS01
unsigned pack(uint8_t *out, const Status *s) {
    out[0] = 'D';
    out[1] = 'S';
    out[2] = '0';
    out[3] = '1';
    unsigned n = 4 + sizeof *s;
    for (unsigned i = 0; i < sizeof *s; i++)
        out[i + 4] = ((const uint8_t *)s)[i];
    uint16_t crc = 0xffff;
    for (unsigned i = 0; i < n; i++) {
        crc ^= out[i] << 8;
        for (unsigned j = 0; j < 8; j++)
            crc = (crc << 1) ^ ((crc & 32768) ? 0x1021 : 0);
    }
    out[n] = crc;
    out[n + 1] = crc >> 8;
    return n + 2;
}
