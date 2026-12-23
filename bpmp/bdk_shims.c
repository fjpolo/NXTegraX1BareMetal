#include <stddef.h>
#include <stdint.h>
#include <soc/t210.h>

void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) *d++ = *s++;
    return dst;
}

void *memset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    while (n--) *d++ = (uint8_t)c;
    return dst;
}

size_t strlen(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

char *strcpy(char *dst, const char *src) {
    char *r = dst;
    while ((*dst++ = *src++) != '\0') {}
    return r;
}

int strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static char lower_c(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
int strcasecmp(const char *a, const char *b) {
    while (*a && (lower_c(*a) == lower_c(*b))) { a++; b++; }
    return (unsigned char)lower_c(*a) - (unsigned char)lower_c(*b);
}

/* Simple bump allocator in DRAM 0x82000000 for BDK temp allocations */
static uint32_t g_heap_ptr = 0x82000000u;
void *malloc(size_t size) {
    size = (size + 15u) & ~15u;
    void *p = (void *)(uintptr_t)g_heap_ptr;
    g_heap_ptr += (uint32_t)size;
    return p;
}
void *zalloc(size_t size) {
    void *p = malloc(size);
    memset(p, 0, size);
    return p;
}
void free(void *p) { (void)p; }

void bpmp_usleep(uint32_t us) {
    uint32_t start = TMR(0x10);
    while ((uint32_t)(TMR(0x10) - start) < us) {}
}

void irq_wait_event(uint32_t irq) { (void)irq; }

uint32_t hw_get_chip_id(void) {
    return (APB_MISC(0x804) >> 4) & 0xFu;
}

typedef struct { uint32_t reg; uint32_t val; } reg_cfg_t;
void reg_write_array(volatile uint32_t *base, const reg_cfg_t *cfg, uint32_t num_cfg) {
    for (uint32_t i = 0; i < num_cfg; i++) base[cfg[i].reg] = cfg[i].val;
}

void bpmp_clk_rate_relaxed(int enable) { (void)enable; }
void se_aes_key_set(uint32_t ks, const void *key, uint32_t size) { (void)ks; (void)key; (void)size; }
void se_key_acc_ctrl(uint32_t ks, uint32_t flags) { (void)ks; (void)flags; }

typedef struct { int mute; } gfx_con_t;
gfx_con_t gfx_con = { 1 };
void gfx_printf(const char *fmt, ...) { (void)fmt; }

int emmc_init_retry(int wait) { (void)wait; return 0; }
int emmc_initialize(int wait) { (void)wait; return 0; }
void emmc_error_count_increment(uint8_t type) { (void)type; }
int mc_client_has_access(void *addr) { (void)addr; return 1; }
void bpmp_mmu_maintenance(uint32_t op, int force) { (void)op; (void)force; }
int ram_disk_read(uint32_t sector, uint32_t sector_count, void *buf) { (void)sector; (void)sector_count; (void)buf; return 1; }
int ram_disk_write(uint32_t sector, uint32_t sector_count, const void *buf) { (void)sector; (void)sector_count; (void)buf; return 1; }
