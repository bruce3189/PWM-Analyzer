#include "FreeRTOS.h"
#include "bsp_oled.h"
#include "queue.h"
#include "signal.h"
#include "stm32f10x.h"
#include "task.h"
#include <stdio.h>
extern void capture_poll(unsigned);
extern void capture_init(void);
extern int pop(unsigned *, unsigned *, unsigned *);
volatile unsigned millis, key_mask, fault_code;
volatile Snapshot watch;
static volatile unsigned online, txerr, sent;
static TaskHandle_t worker, painter, sender;
static QueueHandle_t tx;
static Monitor m;

// PB12 至 PB15 低电平有效。只锁存事件，业务处理在任务中执行。
void vApplicationTickHook(void) {
    millis++;
    key_mask |= debounce((~GPIOB->IDR >> 12) & 15);
}
void fault(unsigned n) {
    __asm volatile("cpsid i");
    fault_code = n;
    for (;;) {
    }
}
void vApplicationStackOverflowHook(TaskHandle_t t, char *name) {
    (void)t;
    (void)name;
    fault(10001);
}
#define REG(a) (*(volatile uint32_t *)(a))
void DelayUs(unsigned us) {
    unsigned t = REG(0xE0001004);
    while (REG(0xE0001004) - t < 72 * us) {
    }
}
void DelayMs(unsigned ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }
static void board(void) {
    SystemCoreClockUpdate();
    if (SystemCoreClock != 72000000)
        fault(23);
    REG(0xE000EDFC) |= 1u << 24;
    REG(0xE0001000) |= 1;
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB | RCC_APB2Periph_USART1,
                           ENABLE);
    GPIO_InitTypeDef g = {0xf000, GPIO_Speed_2MHz, GPIO_Mode_IPU};
    GPIO_Init(GPIOB, &g);
    g.GPIO_Pin = GPIO_Pin_9;
    g.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &g);
    USART_InitTypeDef u;
    USART_StructInit(&u);
    u.USART_BaudRate = 115200;
    u.USART_Mode = USART_Mode_Tx;
    USART_Init(USART1, &u);
    USART_DMACmd(USART1, USART_DMAReq_Tx, ENABLE);
    USART_Cmd(USART1, ENABLE);
    DMA1_Channel4->CPAR = (uint32_t)&USART1->DR;
    DMA1_Channel4->CCR = DMA_CCR4_DIR | DMA_CCR4_MINC | DMA_CCR4_TCIE | DMA_CCR4_TEIE;
    NVIC_SetPriorityGrouping(3);
    NVIC_SetPriority(DMA1_Channel4_IRQn, 7);
    NVIC_EnableIRQ(DMA1_Channel4_IRQn);
    capture_init();
}
void DMA1_Channel4_IRQHandler(void) {
    BaseType_t wake = pdFALSE;
    DMA1_Channel4->CCR &= ~DMA_CCR4_EN;
    if (DMA1->ISR & DMA_ISR_TEIF4)
        txerr++;
    else
        sent++;
    DMA1->IFCR = DMA_IFCR_CGIF4;
    vTaskNotifyGiveFromISR(sender, &wake);
    portYIELD_FROM_ISR(wake);
}

// 发送缓冲在 DMA 完成前保持不变。通知来自 DMA1 通道 4 中断。
static void transmit(void *arg) {
    (void)arg;
    static uint8_t data[sizeof(Status) + 6];
    Status s;
    for (;;) {
        xQueueReceive(tx, &s, portMAX_DELAY);
        DMA1_Channel4->CMAR = (uint32_t)data;
        DMA1_Channel4->CNDTR = pack(data, &s);
        DMA1_Channel4->CCR |= DMA_CCR4_EN;
        if (!ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(150)))
            fault(10004);
    }
}

// 唯一修改 Monitor 的任务。先处理捕获，再判断超时，最后发布快照。
static void process(void *arg) {
    (void)arg;
    board();
    unsigned last = 0, version = 0, old = 99;
    Status *s = &m.s;
    for (;;) {
        unsigned t, ms, flags;
        while (pop(&t, &ms, &flags))
            pulse(&m, t, ms, flags);
        taskENTER_CRITICAL();
        unsigned keys = key_mask;
        key_mask = 0;
        unsigned now = millis;
        capture_poll(now);
        if (s->state != HOLD)
            s->level = !!(GPIOA->IDR & GPIO_Pin_11);
        taskEXIT_CRITICAL();
        advance(&m, now, keys);
        if (now - last >= 200 || keys || (old != s->state && now - last >= 40)) {
            last = now;
            old = s->state;
            s->oled = online;
            s->txerr = txerr;
            s->tx = sent;
            s->heap = xPortGetMinimumEverFreeHeapSize();
            s->stack[0] = uxTaskGetStackHighWaterMark(worker);
            s->stack[1] = uxTaskGetStackHighWaterMark(sender);
            s->stack[2] = uxTaskGetStackHighWaterMark(painter);
            // PC 读取时核对首尾版本，跳过更新到一半的快照。
            watch.magic = 0x31305344;
            watch.version = ++version;
            watch.s = *s;
            watch.end = version;
            xTaskNotifyGive(painter);
            xQueueOverwrite(tx, s);
        }
        vTaskDelay(1);
    }
}
static void row(unsigned i, const char *text) {
    char out[17];
    unsigned n = 0;
    while (n < 16 && text[n]) {
        out[n] = text[n];
        n++;
    }
    while (n < 16)
        out[n++] = ' ';
    out[16] = 0;
    OLED_ShowString(0, 2 * i, out);
}

// 临界区只复制状态。格式化和 I2C 写屏都在退出临界区后执行。
static void draw(void *arg) {
    (void)arg;
    online = OLED_Init() == 0;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (!online)
            continue;
        taskENTER_CRITICAL();
        Status s = watch.s;
        taskEXIT_CRITICAL();
        char buf[40];
        const char *title = s.state == HOLD      ? "HOLD"
                            : s.state == INVALID ? "CHECK INPUT"
                            : s.state == SYNCING ? "SYNC"
                            : s.state == LOST    ? "NO EDGES"
                            : s.state == WAIT    ? "WAIT"
                            : s.page == 0        ? "PWM"
                            : s.page == 1        ? "WIDTH"
                                                 : "STATS";
        sprintf(buf, "%-12s %u/3", title, s.page + 1);
        row(0, buf);
        if (s.page == 2) {
            sprintf(buf, "Cycles %u", s.cycles);
            row(1, buf);
            sprintf(buf, "Lost   %u", s.losses);
            row(2, buf);
            sprintf(buf, "Errors %u", s.errors);
            row(3, buf);
        } else if (!s.valid) {
            row(1, s.level ? "PA11       HIGH" : "PA11        LOW");
            row(2, s.state == HOLD      ? "START to resume"
                   : s.state == INVALID ? "Range / capture"
                   : s.state == SYNCING ? "Need 3 cycles"
                                        : "No PWM detected");
            row(3, s.state == HOLD ? "Reading held" : "J6-13  GND J6-1");
        } else if (s.page == 0) {
            sprintf(buf, "Freq %u.%02u Hz", s.hz100 / 100, s.hz100 % 100);
            row(1, buf);
            sprintf(buf, "Duty %u.%u %%", s.duty10 / 10, s.duty10 % 10);
            row(2, buf);
            char bar[17] = "[              ]";
            for (unsigned i = 0; i < (14 * s.duty10 + 500) / 1000; i++)
                bar[i + 1] = '#';
            row(3, bar);
        } else {
            sprintf(buf, "High %u us", s.high);
            row(1, buf);
            sprintf(buf, "Low  %u us", s.period - s.high);
            row(2, buf);
            sprintf(buf, "T    %u us", s.period);
            row(3, buf);
        }
        OLED_Refresh();
    }
}

// 单元素队列保留最新状态，屏幕与串口不阻塞采集。
int main(void) {
    tx = xQueueCreate(1, sizeof(Status));
    if (!tx)
        fault(108);
    if (xTaskCreate(process, "TIM1", 320, NULL, 3, &worker) != pdPASS)
        fault(109);
    if (xTaskCreate(transmit, "TX", 192, NULL, 2, &sender) != pdPASS)
        fault(110);
    if (xTaskCreate(draw, "OLED", 384, NULL, 1, &painter) != pdPASS)
        fault(111);
    vTaskStartScheduler();
    fault(10005);
    return 0;
}
