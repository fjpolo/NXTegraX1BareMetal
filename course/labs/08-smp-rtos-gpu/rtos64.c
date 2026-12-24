#include "rtos64.h"

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

/* Tegra X1 GIC-400 + System Counter */
#define GICD_BASE       0x50041000u
#define GICC_BASE       0x50042000u
#define GICD_CTLR       (GICD_BASE + 0x000u)
#define GICD_IGROUPR0   (GICD_BASE + 0x080u)
#define GICD_ISENABLER0 (GICD_BASE + 0x100u)
#define GICD_IPRIORITY7 (GICD_BASE + 0x41Cu)
#define GICC_CTLR       (GICC_BASE + 0x000u)
#define GICC_PMR        (GICC_BASE + 0x004u)
#define GICC_IAR        (GICC_BASE + 0x00Cu)
#define GICC_EOIR       (GICC_BASE + 0x010u)

#define SYSCTR0_CNTCR   0x700F0000u
#define SYSCTR0_CNTFID0 0x700F0020u

#define TIMER_PPI_EL3   29u
#define TEGRA_CNTFREQ   19200000u
#define TICK_RELOAD     (TEGRA_CNTFREQ / configTICK_RATE_HZ)

#define MAX_TASKS       16
#define MAX_SEMS        16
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
    uint32_t    core_mask;
    int32_t     running_on;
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
static int32_t s_current[RTOS_MAX_CORES] = { -1, -1, -1, -1 };
static volatile TickType_t s_ticks = 0;
static volatile uint32_t s_ctx_switches[RTOS_MAX_CORES] = { 0, 0, 0, 0 };
static volatile uint32_t s_rtos_lock = 0;
static volatile uint32_t s_rtos_started = 0;

static struct Semaphore_t s_sems[MAX_SEMS];
static uint32_t s_num_sems = 0;

uint32_t uxTaskGetCoreId(void) {
    uint64_t mpidr;
    __asm__ volatile("mrs %0, mpidr_el1" : "=r"(mpidr));
    return (uint32_t)(mpidr & 3u);
}

void rtos_spin_lock(volatile uint32_t *lock) {
    uint32_t tmp, status;
    __asm__ volatile(
        "1: ldaxr %w0, [%2]\n"
        "   cbnz  %w0, 1b\n"
        "   mov   %w0, #1\n"
        "   stlxr %w1, %w0, [%2]\n"
        "   cbnz  %w1, 1b\n"
        "   dmb   ish\n"
        : "=&r"(tmp), "=&r"(status)
        : "r"(lock)
        : "memory");
}

void rtos_spin_unlock(volatile uint32_t *lock) {
    __asm__ volatile(
        "dmb  ish\n"
        "stlr wzr, [%0]\n"
        :
        : "r"(lock)
        : "memory");
}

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
    uint64_t ctl = 1u;
    __asm__ volatile("msr cntps_ctl_el1, %0" :: "r"(ctl));
    __asm__ volatile("isb");
}

static void gic_per_core_init(void) {
    uint64_t freq = TEGRA_CNTFREQ;
    __asm__ volatile("msr cntfrq_el0, %0" :: "r"(freq));

    uint64_t scr;
    __asm__ volatile("mrs %0, scr_el3" : "=r"(scr));
    scr |= (1u << 1) | (1u << 2);
    __asm__ volatile("msr scr_el3, %0" :: "r"(scr));
    __asm__ volatile("msr vbar_el3, %0" :: "r"(rtos_vectors));
    __asm__ volatile("isb");

    /* Per-core banked GIC-400 PPI 29 enable & CPU interface */
    REG32(GICD_IGROUPR0) = 0u;
    REG32(GICD_IPRIORITY7) &= ~(0xFFu << 8);
    REG32(GICD_ISENABLER0) = (1u << TIMER_PPI_EL3);
    REG32(GICC_PMR) = 0xFFu;
    REG32(GICC_CTLR) = 1u;

    timer_arm_next();
}

static int32_t pick_next_task_locked(uint32_t core_id) {
    UBaseType_t best_prio = 0;
    int32_t best = -1;
    int32_t cur = s_current[core_id];
    uint32_t start = (cur >= 0) ? (uint32_t)(cur + 1) : 0u;
    uint32_t core_bit = (1u << core_id);

    for (uint32_t k = 0; k < s_num_tasks; k++) {
        uint32_t idx = (start + k) % s_num_tasks;
        if (s_tcbs[idx].state != TASK_READY) continue;
        if ((s_tcbs[idx].core_mask & core_bit) == 0u) continue;
        if (s_tcbs[idx].running_on >= 0 && s_tcbs[idx].running_on != (int32_t)core_id) continue;
        if (best < 0 || s_tcbs[idx].priority > best_prio) {
            best = (int32_t)idx;
            best_prio = s_tcbs[idx].priority;
        }
    }
    return (best >= 0) ? best : (int32_t)core_id;
}

uint64_t rtos_on_yield(uint64_t cur_sp) {
    uint32_t core_id = uxTaskGetCoreId();
    rtos_spin_lock(&s_rtos_lock);

    int32_t cur = s_current[core_id];
    if (cur >= 0) {
        s_tcbs[cur].sp = cur_sp;
        s_tcbs[cur].running_on = -1;
    }

    int32_t next = pick_next_task_locked(core_id);
    if (next != cur) {
        s_ctx_switches[core_id]++;
        s_current[core_id] = next;
    }
    s_tcbs[next].running_on = (int32_t)core_id;
    uint64_t next_sp = s_tcbs[next].sp;

    rtos_spin_unlock(&s_rtos_lock);
    return next_sp;
}

uint64_t rtos_on_irq(uint64_t cur_sp) {
    uint32_t core_id = uxTaskGetCoreId();
    uint32_t iar = REG32(GICC_IAR);
    uint32_t irq = iar & 0x3FFu;

    rtos_spin_lock(&s_rtos_lock);

    if (irq == TIMER_PPI_EL3) {
        timer_arm_next();
        if (core_id == 0u) {
            s_ticks++;
            for (uint32_t i = 0; i < s_num_tasks; i++) {
                if (s_tcbs[i].state == TASK_DELAYED && (int32_t)(s_ticks - s_tcbs[i].wake_tick) >= 0) {
                    s_tcbs[i].state = TASK_READY;
                }
            }
        }
    }
    if (irq < 1020u) {
        REG32(GICC_EOIR) = iar;
    }

    int32_t cur = s_current[core_id];
    if (cur >= 0) {
        s_tcbs[cur].sp = cur_sp;
        s_tcbs[cur].running_on = -1;
    }

    int32_t next = pick_next_task_locked(core_id);
    if (next != cur) {
        s_ctx_switches[core_id]++;
        s_current[core_id] = next;
    }
    s_tcbs[next].running_on = (int32_t)core_id;
    uint64_t next_sp = s_tcbs[next].sp;

    rtos_spin_unlock(&s_rtos_lock);
    return next_sp;
}

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t pxTaskCode,
                                   const char *pcName,
                                   uint32_t usStackWords,
                                   void *pvParameters,
                                   UBaseType_t uxPriority,
                                   TaskHandle_t *pxCreatedTask,
                                   uint32_t uxCoreMask) {
    (void)usStackWords;
    if (!pxTaskCode || uxCoreMask == 0u) return pdFAIL;

    rtos_spin_lock(&s_rtos_lock);
    if (s_num_tasks >= MAX_TASKS) {
        rtos_spin_unlock(&s_rtos_lock);
        return pdFAIL;
    }

    struct TCB_t *tcb = &s_tcbs[s_num_tasks];
    tcb->priority = uxPriority;
    tcb->state = TASK_READY;
    tcb->wake_tick = 0;
    tcb->wait_sem = 0;
    tcb->core_mask = uxCoreMask;
    tcb->running_on = -1;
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
    rtos_spin_unlock(&s_rtos_lock);
    return pdPASS;
}

BaseType_t xTaskCreate(TaskFunction_t pxTaskCode,
                       const char *pcName,
                       uint32_t usStackWords,
                       void *pvParameters,
                       UBaseType_t uxPriority,
                       TaskHandle_t *pxCreatedTask) {
    return xTaskCreatePinnedToCore(pxTaskCode, pcName, usStackWords, pvParameters,
                                   uxPriority, pxCreatedTask, tskCORE_ANY);
}

static void start_scheduler_on_core(uint32_t core_id) {
    gic_per_core_init();
    rtos_spin_lock(&s_rtos_lock);
    int32_t first = pick_next_task_locked(core_id);
    s_current[core_id] = first;
    s_tcbs[first].running_on = (int32_t)core_id;
    uint64_t sp = s_tcbs[first].sp;
    rtos_spin_unlock(&s_rtos_lock);
    rtos_start_first_task(sp);
}

void vTaskStartScheduler(void) {
    /* Create 4 per-core idle tasks (indices 0..3 if created first, or fallback) */
    xTaskCreatePinnedToCore(prvIdleTask, "IDLE0", 256, 0, 0, 0, (1u << 0));
    xTaskCreatePinnedToCore(prvIdleTask, "IDLE1", 256, 0, 0, 0, (1u << 1));
    xTaskCreatePinnedToCore(prvIdleTask, "IDLE2", 256, 0, 0, 0, (1u << 2));
    xTaskCreatePinnedToCore(prvIdleTask, "IDLE3", 256, 0, 0, 0, (1u << 3));

    /* Enable Tegra X1 System Counter & GIC Distributor once on Core 0 */
    REG32(SYSCTR0_CNTFID0) = TEGRA_CNTFREQ;
    REG32(SYSCTR0_CNTCR)   = 3u;
    REG32(GICD_CTLR)       = 1u;

    __asm__ volatile("dmb ish" ::: "memory");
    s_rtos_started = 1u;
    __asm__ volatile("dsb sy\n sev" ::: "memory");

    start_scheduler_on_core(0u);
}

void secondary_rtos_main(uint32_t core_id) {
    while (!s_rtos_started) {
        __asm__ volatile("wfe");
    }
    start_scheduler_on_core(core_id);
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
    rtos_spin_lock(&s_rtos_lock);
    uint32_t core_id = uxTaskGetCoreId();
    int32_t cur = s_current[core_id];
    s_tcbs[cur].wake_tick = s_ticks + xTicksToDelay;
    s_tcbs[cur].state = TASK_DELAYED;
    rtos_spin_unlock(&s_rtos_lock);
    __asm__ volatile("msr daifclr, #0x3" ::: "memory");
    taskYIELD();
}

TickType_t xTaskGetTickCount(void) {
    return s_ticks;
}

uint32_t uxTaskGetCoreContextSwitches(uint32_t core_id) {
    return (core_id < RTOS_MAX_CORES) ? s_ctx_switches[core_id] : 0u;
}

uint32_t uxTaskGetContextSwitches(void) {
    return s_ctx_switches[0] + s_ctx_switches[1] + s_ctx_switches[2] + s_ctx_switches[3];
}

SemaphoreHandle_t xSemaphoreCreateBinary(void) {
    rtos_spin_lock(&s_rtos_lock);
    if (s_num_sems >= MAX_SEMS) {
        rtos_spin_unlock(&s_rtos_lock);
        return 0;
    }
    struct Semaphore_t *sem = &s_sems[s_num_sems++];
    sem->count = 0;
    rtos_spin_unlock(&s_rtos_lock);
    return sem;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t xSemaphore, TickType_t xTicksToWait) {
    if (!xSemaphore) return pdFAIL;
    TickType_t start = s_ticks;
    for (;;) {
        __asm__ volatile("msr daifset, #0x3" ::: "memory");
        rtos_spin_lock(&s_rtos_lock);
        if (xSemaphore->count > 0) {
            xSemaphore->count = 0;
            rtos_spin_unlock(&s_rtos_lock);
            __asm__ volatile("msr daifclr, #0x3" ::: "memory");
            return pdTRUE;
        }
        if (xTicksToWait == 0 || (xTicksToWait != portMAX_DELAY && (s_ticks - start) >= xTicksToWait)) {
            rtos_spin_unlock(&s_rtos_lock);
            __asm__ volatile("msr daifclr, #0x3" ::: "memory");
            return pdFALSE;
        }
        uint32_t core_id = uxTaskGetCoreId();
        int32_t cur = s_current[core_id];
        s_tcbs[cur].state = TASK_BLOCKED_SEM;
        s_tcbs[cur].wait_sem = xSemaphore;
        rtos_spin_unlock(&s_rtos_lock);
        __asm__ volatile("msr daifclr, #0x3" ::: "memory");
        taskYIELD();
    }
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t xSemaphore) {
    if (!xSemaphore) return pdFAIL;
    __asm__ volatile("msr daifset, #0x3" ::: "memory");
    rtos_spin_lock(&s_rtos_lock);
    xSemaphore->count = 1;
    for (uint32_t i = 0; i < s_num_tasks; i++) {
        if (s_tcbs[i].state == TASK_BLOCKED_SEM && s_tcbs[i].wait_sem == xSemaphore) {
            s_tcbs[i].wait_sem = 0;
            s_tcbs[i].state = TASK_READY;
        }
    }
    rtos_spin_unlock(&s_rtos_lock);
    __asm__ volatile("msr daifclr, #0x3" ::: "memory");
    taskYIELD();
    return pdTRUE;
}

