#include "rtos64.h"

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

/* Tegra X1 GIC-400 */
#define GICD_BASE       0x50041000u
#define GICC_BASE       0x50042000u
#define GICD_CTLR       (GICD_BASE + 0x000u)
#define GICD_IGROUPR0   (GICD_BASE + 0x080u)
#define GICD_ISENABLER0 (GICD_BASE + 0x100u)
#define GICC_CTLR       (GICC_BASE + 0x000u)
#define GICC_PMR        (GICC_BASE + 0x004u)
#define GICC_IAR        (GICC_BASE + 0x00Cu)
#define GICC_EOIR       (GICC_BASE + 0x010u)

#define TIMER_PPI_EL3   29u
#define TEGRA_CNTFREQ   19200000u
#define TICK_RELOAD     (TEGRA_CNTFREQ / configTICK_RATE_HZ)

#define MAX_TASKS       8
#define MAX_SEMS        8
#define STACK_WORDS_MAX 2048u
#define CONTEXT_SLOTS   34u
#define SPSR_EL3H_IRQ   0x0000000Du

typedef enum {
    TASK_READY = 0,
    TASK_DELAYED,
    TASK_BLOCKED_SEM
} TaskState_t;

struct TCB_t {
    uint64_t    sp;
    UBaseType_t priority;
    TaskState_t state;
    TickType_t  wake_tick;
    SemaphoreHandle_t wait_sem;
    const char *name;
    uint64_t    stack[STACK_WORDS_MAX] __attribute__((aligned(16)));
};

struct Semaphore_t {
    volatile uint32_t count;
};

extern char rtos_vectors[];
extern void rtos_start_first_task(uint64_t first_sp);
extern void rtos_yield_trap(void);

static struct TCB_t s_tcbs[MAX_TASKS];
static uint32_t s_num_tasks = 0;
static int32_t s_current = -1;
static volatile TickType_t s_ticks = 0;
static volatile uint32_t s_ctx_switches = 0;

static struct Semaphore_t s_sems[MAX_SEMS];
static uint32_t s_num_sems = 0;

static void vTaskExitTrap(void) {
    while (1) {
        __asm__ volatile("wfi");
    }
}

static void prvIdleTask(void *arg) {
    (void)arg;
    while (1) {
        __asm__ volatile("wfi");
    }
}

static void timer_arm_next(void) {
    uint64_t reload = TICK_RELOAD;
    __asm__ volatile("msr cntps_tval_el1, %0" :: "r"(reload));
    uint64_t ctl = 1u; /* ENABLE=1, IMASK=0 */
    __asm__ volatile("msr cntps_ctl_el1, %0" :: "r"(ctl));
    __asm__ volatile("isb");
}

#define SYSCTR0_CNTCR   0x700F0000u
#define SYSCTR0_CNTFID0 0x700F0020u

static void gic_timer_init(void) {
    /* Enable Tegra X1 System Counter (SYSCTR0) at 19.2 MHz so CNTPCT_EL0 ticks */
    REG32(SYSCTR0_CNTFID0) = TEGRA_CNTFREQ;
    REG32(SYSCTR0_CNTCR)   = 3u; /* EN=1, HDBG=1 */
    uint64_t freq = TEGRA_CNTFREQ;
    __asm__ volatile("msr cntfrq_el0, %0" :: "r"(freq));

    /* Route EL3 IRQs/FIQs to EL3 and install vector table */
    uint64_t scr;
    __asm__ volatile("mrs %0, scr_el3" : "=r"(scr));
    scr |= (1u << 1) | (1u << 2); /* IRQ=1, FIQ=1 */
    __asm__ volatile("msr scr_el3, %0" :: "r"(scr));
    __asm__ volatile("msr vbar_el3, %0" :: "r"(rtos_vectors));
    __asm__ volatile("isb");

    /* GIC-400 Group 0 enable for PPI 29 (EL3 Secure Physical Timer) */
    REG32(GICD_CTLR) = 0u;
    REG32(GICD_IGROUPR0) = 0u;
    REG32(GICD_BASE + 0x41Cu) &= ~(0xFFu << 8); /* Priority 0 for PPI 29 */
    REG32(GICD_ISENABLER0) = (1u << TIMER_PPI_EL3);
    REG32(GICD_CTLR) = 1u;

    REG32(GICC_PMR) = 0xFFu;
    REG32(GICC_CTLR) = 1u;

    timer_arm_next();
}

static int32_t pick_next_task(void) {
    UBaseType_t best_prio = 0;
    int32_t best = -1;
    uint32_t start = (s_current >= 0) ? (uint32_t)(s_current + 1) : 0u;
    for (uint32_t k = 0; k < s_num_tasks; k++) {
        uint32_t idx = (start + k) % s_num_tasks;
        if (s_tcbs[idx].state != TASK_READY) continue;
        if (best < 0 || s_tcbs[idx].priority > best_prio) {
            best = (int32_t)idx;
            best_prio = s_tcbs[idx].priority;
        }
    }
    return (best >= 0) ? best : 0;
}

uint64_t rtos_on_yield(uint64_t cur_sp) {
    if (s_current >= 0) {
        s_tcbs[s_current].sp = cur_sp;
    }
    int32_t next = pick_next_task();
    if (next != s_current) {
        s_ctx_switches++;
        s_current = next;
    }
    return s_tcbs[s_current].sp;
}

uint64_t rtos_on_irq(uint64_t cur_sp) {
    uint32_t iar = REG32(GICC_IAR);
    uint32_t irq = iar & 0x3FFu;

    if (irq == TIMER_PPI_EL3) {
        s_ticks++;
        timer_arm_next();

        for (uint32_t i = 0; i < s_num_tasks; i++) {
            if (s_tcbs[i].state == TASK_DELAYED && (int32_t)(s_ticks - s_tcbs[i].wake_tick) >= 0) {
                s_tcbs[i].state = TASK_READY;
            }
        }
    }
    if (irq < 1020u) {
        REG32(GICC_EOIR) = iar;
    }

    if (s_current >= 0) {
        s_tcbs[s_current].sp = cur_sp;
    }
    int32_t next = pick_next_task();
    if (next != s_current) {
        s_ctx_switches++;
        s_current = next;
    }
    return s_tcbs[s_current].sp;
}

BaseType_t xTaskCreate(TaskFunction_t pxTaskCode,
                       const char *pcName,
                       uint32_t usStackWords,
                       void *pvParameters,
                       UBaseType_t uxPriority,
                       TaskHandle_t *pxCreatedTask) {
    (void)usStackWords;
    if (s_num_tasks >= MAX_TASKS || !pxTaskCode) return pdFAIL;

    struct TCB_t *tcb = &s_tcbs[s_num_tasks];
    tcb->priority = uxPriority;
    tcb->state = TASK_READY;
    tcb->wake_tick = 0;
    tcb->wait_sem = 0;
    tcb->name = pcName;

    uint64_t *frame = &tcb->stack[STACK_WORDS_MAX - CONTEXT_SLOTS];
    for (uint32_t i = 0; i < CONTEXT_SLOTS; i++) frame[i] = 0;
    frame[0] = (uint64_t)(uintptr_t)pvParameters;
    frame[30] = (uint64_t)(uintptr_t)vTaskExitTrap;
    frame[31] = (uint64_t)(uintptr_t)pxTaskCode;
    frame[32] = SPSR_EL3H_IRQ;
    tcb->sp = (uint64_t)(uintptr_t)frame;

    if (pxCreatedTask) *pxCreatedTask = tcb;
    s_num_tasks++;
    return pdPASS;
}

void vTaskStartScheduler(void) {
    xTaskCreate(prvIdleTask, "IDLE", 256, 0, 0, 0);
    gic_timer_init();
    s_current = pick_next_task();
    rtos_start_first_task(s_tcbs[s_current].sp);
}

void taskYIELD(void) {
    rtos_yield_trap();
}

void vTaskDelay(TickType_t xTicksToDelay) {
    if (xTicksToDelay == 0) {
        taskYIELD();
        return;
    }
    __asm__ volatile("msr daifset, #0x3" ::: "memory");
    s_tcbs[s_current].wake_tick = s_ticks + xTicksToDelay;
    s_tcbs[s_current].state = TASK_DELAYED;
    __asm__ volatile("msr daifclr, #0x3" ::: "memory");
    taskYIELD();
}

TickType_t xTaskGetTickCount(void) {
    return s_ticks;
}

uint32_t uxTaskGetContextSwitches(void) {
    return s_ctx_switches;
}

SemaphoreHandle_t xSemaphoreCreateBinary(void) {
    if (s_num_sems >= MAX_SEMS) return 0;
    struct Semaphore_t *sem = &s_sems[s_num_sems++];
    sem->count = 0;
    return sem;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t xSemaphore, TickType_t xTicksToWait) {
    if (!xSemaphore) return pdFAIL;
    TickType_t start = s_ticks;
    for (;;) {
        __asm__ volatile("msr daifset, #0x3" ::: "memory");
        if (xSemaphore->count > 0) {
            xSemaphore->count = 0;
            __asm__ volatile("msr daifclr, #0x3" ::: "memory");
            return pdTRUE;
        }
        if (xTicksToWait == 0 || (xTicksToWait != portMAX_DELAY && (s_ticks - start) >= xTicksToWait)) {
            __asm__ volatile("msr daifclr, #0x3" ::: "memory");
            return pdFALSE;
        }
        s_tcbs[s_current].state = TASK_BLOCKED_SEM;
        s_tcbs[s_current].wait_sem = xSemaphore;
        __asm__ volatile("msr daifclr, #0x3" ::: "memory");
        taskYIELD();
    }
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t xSemaphore) {
    if (!xSemaphore) return pdFAIL;
    __asm__ volatile("msr daifset, #0x3" ::: "memory");
    xSemaphore->count = 1;
    for (uint32_t i = 0; i < s_num_tasks; i++) {
        if (s_tcbs[i].state == TASK_BLOCKED_SEM && s_tcbs[i].wait_sem == xSemaphore) {
            s_tcbs[i].wait_sem = 0;
            s_tcbs[i].state = TASK_READY;
        }
    }
    __asm__ volatile("msr daifclr, #0x3" ::: "memory");
    taskYIELD();
    return pdTRUE;
}

