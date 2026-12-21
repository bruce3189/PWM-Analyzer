#include "signal.h"
#include "stm32f10x.h"
extern volatile unsigned millis;
typedef struct {
    unsigned t, ms, flags;
} Sample;
// 单生产者、单消费者。留一个空槽区分满和空，最多缓存 31 条。
enum { SLOT_COUNT = 32, SLOT_MASK = SLOT_COUNT - 1,
       MAX_SERVICES_PER_TICK = 18, CAPTURE_BACKOFF_MS = 100 };
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert((SLOT_COUNT & SLOT_MASK) == 0, "ring size must be a power of two");
#endif
static volatile Sample buf[SLOT_COUNT];
static volatile unsigned head, tail;
static unsigned drops;
int pop(unsigned *t, unsigned *ms, unsigned *flags) {
    unsigned i = tail;
    if (i == head)
        return 0;
    *t = buf[i].t;
    *ms = buf[i].ms;
    *flags = buf[i].flags;
    tail = (i + 1) & SLOT_MASK;
    return 1;
}
static volatile uint32_t base;
void capture_init(void) {
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_TIM1, ENABLE);
    GPIO_InitTypeDef g = {GPIO_Pin_11, GPIO_Speed_2MHz, GPIO_Mode_IPD};
    GPIO_Init(GPIOA, &g);
    TIM1->PSC = 71;
    TIM1->ARR = 65535;
    TIM1->EGR = TIM_EGR_UG;
    TIM1->CCMR2 = TIM_CCMR2_CC4S_0 | TIM_CCMR2_CC3S_1; // TI4 直接/间接输入
    TIM1->SR = 0;

    NVIC_SetPriority(TIM1_UP_IRQn, 5);
    NVIC_SetPriority(TIM1_CC_IRQn, 5);
    NVIC_EnableIRQ(TIM1_UP_IRQn);
    NVIC_EnableIRQ(TIM1_CC_IRQn);
    TIM1->DIER = TIM_DIER_UIE | TIM_DIER_CC4IE | TIM_DIER_CC3IE;
    TIM1->CCER = TIM_CCER_CC4E | TIM_CCER_CC3E | TIM_CCER_CC3P;
    TIM1->CR1 = TIM_CR1_CEN;
}

// 溢出和捕获同优先级。若同时挂起，低半区的捕获视为回绕后到达。
// 假设中断响应时间短于半个计数周期，即约 32.768 ms。

static unsigned stamp(unsigned low, unsigned flags) {
    return base + low + (((flags & TIM_SR_UIF) && low < 32768) ? 65536u : 0);
}
static void push(unsigned t, unsigned flags) {
    unsigned next = (head + 1) & SLOT_MASK;
    if (next == tail) {
        drops = DROP;
        return;
    }
    buf[head].t = t;
    buf[head].ms = millis;
    buf[head].flags = flags | drops;
    drops = 0;
    head = next;
}
// 异常密集的输入先停捕获，避免中断持续抢占任务。更新中断仍维护高位。
static volatile unsigned blocked, until;
void capture_poll(unsigned now) {
    if (blocked && (int32_t)(now - until) >= 0) {
        TIM1->SR = TIM_SR_UIF;
        blocked = 0;
        TIM1->DIER = TIM_DIER_UIE | TIM_DIER_CC4IE | TIM_DIER_CC3IE;
    }
}
static void service(void) {
    static unsigned tick, hits;
    unsigned f = TIM1->SR;
    unsigned r = f & TIM_SR_CC4IF, d = f & TIM_SR_CC3IF;
    unsigned a = r ? stamp(TIM1->CCR4, f) : 0, b = d ? stamp(TIM1->CCR3, f) : 0;
    if (f & TIM_SR_UIF) {
        TIM1->SR = (uint16_t)~TIM_SR_UIF;
        base += 65536;
    }
    if (blocked || !(r | d))
        return;
    if (tick != millis) {
        tick = millis;
        hits = 0;
    }
    if (++hits > MAX_SERVICES_PER_TICK) {
        TIM1->DIER = TIM_DIER_UIE;
        until = millis + CAPTURE_BACKOFF_MS;
        blocked = 1;
        push(0, DROP);
        return;
    }
    unsigned lost = (f | TIM1->SR) & (TIM_SR_CC3OF | TIM_SR_CC4OF);
    if (lost) {
        TIM1->SR = (uint16_t)~lost;
        push(0, DROP);
        return;
    }
    if (r && d && (int32_t)(a - b) > 0) {
        push(b, 0);
        push(a, RISE);
    } else {
        if (r)
            push(a, RISE);
        if (d)
            push(b, 0);
    }
}
void TIM1_CC_IRQHandler(void) { service(); }
void TIM1_UP_IRQHandler(void) { service(); }
