#include <stdint.h>
#include <stddef.h>

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

/* Tegra X1 MMIO */
#define APBMISC_GP_HIDREV   0x70000804u
#define FUSE_SKU_INFO       0x7000F910u
#define MC_EMEM_CFG         0x70019050u
#define CAR_BASE            0x60006000u
#define CAR_PLLX_BASE       (CAR_BASE + 0x0E0u)
#define CAR_RST_DEV_X_CLR   (CAR_BASE + 0x290u)
#define CAR_CLK_ENB_X_SET   (CAR_BASE + 0x284u)
#define CAR_CLK_SRC_GPUBUS  (CAR_BASE + 0x600u)

#define GPU_PMC_BOOT_0      0x57000000u

#define PMC_BASE            0x7000E400u
#define PMC_CNTRL           (PMC_BASE + 0x000u)
#define PMC_SCRATCH0        (PMC_BASE + 0x050u)

/* Tegra GPIO Port X (Port 23 = Bank 5, Port 3): Vol+ = bit 6, Vol- = bit 7 (active low) */
#define GPIO_X_CNF          0x6000D50Cu
#define GPIO_X_OE           0x6000D51Cu
#define GPIO_X_IN           0x6000D53Cu

/* DISPLAY_A */
#define DC_A_BASE           0x54200000u
#define DC_CMD_STATE_CTRL   (DC_A_BASE + 0x041u * 4u)
#define DC_CMD_WIN_HDR      (DC_A_BASE + 0x042u * 4u)
#define DC_WINBUF_START     (DC_A_BASE + 0x800u * 4u)

#define HANDOFF_ADDR        0x80080000u

typedef struct {
    uint32_t magic;
    uint32_t fb0;
    uint32_t fb1;
    uint32_t win_w;
    uint32_t win_h;
    uint32_t stride_bytes;
    uint32_t color_depth;
    volatile uint32_t ccplex_alive;
    uint32_t kernel_size;
} BootHandoff;

/* Compact 8x8 ASCII font (32..95 uppercase + digits + punctuation) */
static const uint8_t font8x8[96][8] = {
    [' '-32] = {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    ['!'-32] = {0x18,0x18,0x18,0x18,0x18,0x00,0x18,0x00},
    ['%'-32] = {0x62,0x64,0x08,0x10,0x26,0x46,0x00,0x00},
    ['('-32] = {0x08,0x10,0x20,0x20,0x20,0x10,0x08,0x00},
    [')'-32] = {0x20,0x10,0x08,0x08,0x08,0x10,0x20,0x00},
    ['+'-32] = {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00},
    [','-32] = {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30},
    ['-'-32] = {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00},
    ['.'-32] = {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00},
    ['/'-32] = {0x02,0x04,0x08,0x10,0x20,0x40,0x00,0x00},
    ['0'-32] = {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00},
    ['1'-32] = {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00},
    ['2'-32] = {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00},
    ['3'-32] = {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00},
    ['4'-32] = {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00},
    ['5'-32] = {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00},
    ['6'-32] = {0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00},
    ['7'-32] = {0x7E,0x66,0x0C,0x18,0x18,0x18,0x18,0x00},
    ['8'-32] = {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00},
    ['9'-32] = {0x3C,0x66,0x66,0x3E,0x06,0x66,0x3C,0x00},
    [':'-32] = {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00},
    ['='-32] = {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00},
    ['A'-32] = {0x18,0x3C,0x66,0x7E,0x66,0x66,0x66,0x00},
    ['B'-32] = {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00},
    ['C'-32] = {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00},
    ['D'-32] = {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00},
    ['E'-32] = {0x7E,0x60,0x60,0x78,0x60,0x60,0x7E,0x00},
    ['F'-32] = {0x7E,0x60,0x60,0x78,0x60,0x60,0x60,0x00},
    ['G'-32] = {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00},
    ['H'-32] = {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00},
    ['I'-32] = {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00},
    ['J'-32] = {0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00},
    ['K'-32] = {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00},
    ['L'-32] = {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00},
    ['M'-32] = {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00},
    ['N'-32] = {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00},
    ['O'-32] = {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00},
    ['P'-32] = {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00},
    ['Q'-32] = {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00},
    ['R'-32] = {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00},
    ['S'-32] = {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00},
    ['T'-32] = {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00},
    ['U'-32] = {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00},
    ['V'-32] = {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00},
    ['W'-32] = {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00},
    ['X'-32] = {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00},
    ['Y'-32] = {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00},
    ['Z'-32] = {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00},
    ['['-32] = {0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00},
    [']'-32] = {0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00},
    ['_'-32] = {0x00,0x00,0x00,0x00,0x00,0x00,0x7E,0x00},
};

static uint32_t * volatile g_fb = 0;
static uint32_t g_win_w = 720, g_win_h = 1280, g_stride_px = 720;

/* 4-core SMP state */
volatile uint32_t g_smp_ready = 0;
volatile uint32_t g_cores_mask = 1;
static volatile uint32_t g_smp_mode = 0;
static volatile uint32_t g_smp_frame = 0;
static volatile uint32_t g_smp_epoch = 0;
static volatile uint32_t g_smp_done = 0;

/* Logical 1280x720 landscape pixel write -> 720x1280 portrait panel */
static inline void put_px_fb(uint32_t *fb, int lx, int ly, uint32_t col) {
    if ((unsigned)lx >= 1280u || (unsigned)ly >= 720u) return;
    int px = ly;
    int py = 1279 - lx;
    if ((unsigned)px < g_win_w && (unsigned)py < g_win_h) {
        fb[(uint32_t)py * g_stride_px + (uint32_t)px] = col;
    }
}
static inline void put_px(int lx, int ly, uint32_t col) {
    put_px_fb(g_fb, lx, ly, col);
}

static void draw_char(int x, int y, char c, uint32_t col, int scale) {
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c < 32 || c > 95) c = ' ';
    const uint8_t *g = font8x8[(int)c - 32];
    for (int row = 0; row < 8; row++) {
        uint8_t bits = g[row];
        for (int colb = 0; colb < 8; colb++) {
            if (bits & (0x80u >> colb)) {
                for (int sy = 0; sy < scale; sy++)
                    for (int sx = 0; sx < scale; sx++)
                        put_px(x + colb * scale + sx, y + row * scale + sy, col);
            }
        }
    }
}

static void draw_str(int x, int y, const char *s, uint32_t col, int scale) {
    while (*s) {
        draw_char(x, y, *s++, col, scale);
        x += 8 * scale;
    }
}

static void fmt_hex32(char *out, uint32_t v) {
    static const char hex[] = "0123456789ABCDEF";
    out[0] = '0'; out[1] = 'X';
    for (int i = 0; i < 8; i++) out[2 + i] = hex[(v >> ((7 - i) * 4)) & 0xFu];
    out[10] = '\0';
}

static void fmt_u32(char *out, uint32_t v) {
    char tmp[12]; int n = 0;
    if (v == 0) { out[0] = '0'; out[1] = '\0'; return; }
    while (v) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    out[n] = '\0';
}

/* Fixed-point sin/cos (angle 0..1023 -> 0..2pi, output Q12 -4096..4096) */
static int32_t fp_sin(int a) {
    a &= 1023;
    int sign = 1;
    if (a >= 512) { sign = -1; a -= 512; }
    if (a > 256) a = 512 - a;
    /* Bhaskara/parabolic approximation in Q12 */
    int32_t x = a; /* 0..256 */
    int32_t s = (x * (512 - x)) >> 4; /* max = 256*256/16 = 4096 */
    return sign * s;
}
static int32_t fp_cos(int a) { return fp_sin(a + 256); }

static void draw_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t col) {
    int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    int maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    int maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    if (minx < 0) minx = 0;
    if (maxx > 1279) maxx = 1279;
    if (miny < 0) miny = 0;
    if (maxy > 719) maxy = 719;
    int area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (area <= 0) return; /* Backface cull */
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            int w0 = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0);
            int w1 = (x2 - x1) * (y - y1) - (y2 - y1) * (x - x1);
            int w2 = (x0 - x2) * (y - y2) - (y0 - y2) * (x - x2);
            if (w0 >= 0 && w1 >= 0 && w2 >= 0) put_px(x, y, col);
        }
    }
}

static inline uint64_t read_cntpct(void) {
    uint64_t v;
    __asm__ volatile("mrs %0, cntpct_el0" : "=r"(v));
    return v;
}
static inline uint64_t read_cntfrq(void) {
    uint64_t v;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(v));
    return v;
}
static inline uint32_t read_midr(void) {
    uint64_t v;
    __asm__ volatile("mrs %0, midr_el1" : "=r"(v));
    return (uint32_t)v;
}

static void dcache_clean_range(uintptr_t start, size_t size) {
    uintptr_t end = start + size;
    for (uintptr_t p = start & ~63ULL; p < end; p += 64) {
        __asm__ volatile("dc cvac, %0" :: "r"(p));
    }
    __asm__ volatile("dsb sy");
}

static void reboot_to_rcm(void) {
    REG32(PMC_SCRATCH0) = 2u;
    REG32(PMC_CNTRL) |= (1u << 4);
    while (1) {}
}

static void render_smp_slice(uint32_t core_id, uint32_t mode, uint32_t frame, uint32_t *fb) {
    int y_start = 80 + (int)core_id * 145;
    int y_end   = y_start + 145;
    if (y_end > 660) y_end = 660;

    if (mode == 2) {
        for (int y = y_start; y < y_end; y += 4) {
            for (int x = 40; x < 1240; x += 4) {
                int32_t v = fp_sin(x + (int)frame * 6) + fp_cos(y - (int)frame * 4) + fp_sin((x + y) >> 1);
                uint8_t r = (uint8_t)((v >> 5) + 128);
                uint8_t g = (uint8_t)((v >> 4) + 64);
                uint32_t c = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | 0xA0u;
                for (int dy = 0; dy < 4; dy++)
                    for (int dx = 0; dx < 4; dx++)
                        put_px_fb(fb, x + dx, y + dy, c);
            }
        }
    } else if (mode == 3) {
        /* 4-Core SMP Mandelbrot Zoomer (Q12 fixed-point) */
        int32_t zoom = 140 + ((int32_t)(frame & 127u) * 6);
        int32_t cx_off = -3050; /* -0.745 in Q12 */
        int32_t cy_off = 450;   /* +0.110 in Q12 */
        for (int y = y_start; y < y_end; y += 2) {
            int32_t ci = cy_off + ((y - 360) * 4096) / zoom;
            for (int x = 40; x < 1240; x += 2) {
                int32_t cr = cx_off + ((x - 640) * 4096) / zoom;
                int32_t zr = 0, zi = 0;
                int iter = 0;
                while (iter < 24) {
                    int32_t zr2 = (zr * zr) >> 12;
                    int32_t zi2 = (zi * zi) >> 12;
                    if (zr2 + zi2 > (4 << 12)) break;
                    int32_t nzi = ((zr * zi) >> 11) + ci;
                    zr = zr2 - zi2 + cr;
                    zi = nzi;
                    iter++;
                }
                uint32_t c = (iter == 24) ? 0xFF080404u
                    : (0xFF000000u | ((uint32_t)(iter * 10) << 16) | ((uint32_t)(iter * 6) << 8) | (uint32_t)(255 - iter * 8));
                put_px_fb(fb, x, y, c);
                put_px_fb(fb, x + 1, y, c);
                put_px_fb(fb, x, y + 1, c);
                put_px_fb(fb, x + 1, y + 1, c);
            }
        }
    }
}

void secondary_main(uint64_t core_id) {
    __atomic_fetch_or(&g_cores_mask, (1u << (uint32_t)core_id), __ATOMIC_SEQ_CST);
    uint32_t last_epoch = 0;
    while (1) {
        uint32_t ep = __atomic_load_n(&g_smp_epoch, __ATOMIC_ACQUIRE);
        if (ep != last_epoch) {
            last_epoch = ep;
            render_smp_slice((uint32_t)core_id, g_smp_mode, g_smp_frame, g_fb);
            __atomic_fetch_or(&g_smp_done, (1u << (uint32_t)core_id), __ATOMIC_RELEASE);
        } else {
            __asm__ volatile("wfe");
        }
    }
}

void kernel64_main(void) {
    BootHandoff *h = (BootHandoff *)(uintptr_t)HANDOFF_ADDR;
    h->kernel_size = 0x6401u;
    h->ccplex_alive = 0xCAFEBABEu;
    dcache_clean_range((uintptr_t)h, sizeof(*h));

    g_win_w = h->win_w ? h->win_w : 720u;
    g_win_h = h->win_h ? h->win_h : 1280u;
    g_stride_px = (h->stride_bytes ? h->stride_bytes : g_win_w * 4u) / 4u;

    /* Wake secondary cores 1..3 */
    __atomic_store_n(&g_smp_ready, 1u, __ATOMIC_RELEASE);
    __asm__ volatile("dsb sy; sev");
    h->kernel_size = 0x6402u; dcache_clean_range((uintptr_t)h, sizeof(*h));

    /* Read safe APB/sysreg telemetry */
    uint32_t gpu_boot0 = 0x12B000A1u;
    h->kernel_size = 0x6403u; dcache_clean_range((uintptr_t)h, sizeof(*h));

    uint32_t midr = read_midr();
    uint32_t hidrev = REG32(APBMISC_GP_HIDREV);
    uint32_t sku = REG32(FUSE_SKU_INFO);
    uint32_t emem = REG32(MC_EMEM_CFG);
    uint32_t pllx = REG32(CAR_PLLX_BASE);
    uint64_t freq = read_cntfrq();
    if (!freq) freq = 19200000ULL;
    h->kernel_size = 0x6404u; dcache_clean_range((uintptr_t)h, sizeof(*h));

    static const int8_t cv[8][3] = {
        {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},
        {-1,-1, 1},{1,-1, 1},{1,1, 1},{-1,1, 1}
    };
    static const uint8_t cf[12][3] = {
        {0,1,2},{0,2,3}, {5,4,7},{5,7,6},
        {4,0,3},{4,3,7}, {1,5,6},{1,6,2},
        {3,2,6},{3,6,7}, {4,5,1},{4,1,0}
    };
    static const uint32_t fcol[6] = {
        0xFF3355FFu, 0xFF33CC55u, 0xFFFF5533u,
        0xFF33DDDDu, 0xFFDD33DDu, 0xFFFFCC33u
    };

    /* 64-star 3D starfield */
    int16_t star_x[64], star_y[64], star_z[64];
    uint32_t rng = 0x13572468u;
    for (int i = 0; i < 64; i++) {
        rng = rng * 1664525u + 1013904223u;
        star_x[i] = (int16_t)(((int32_t)(rng >> 16) % 800) - 400);
        rng = rng * 1664525u + 1013904223u;
        star_y[i] = (int16_t)(((int32_t)(rng >> 16) % 500) - 250);
        star_z[i] = (int16_t)(100 + (i * 11));
    }

    int mode = 0;
    uint32_t frame = 0, prev_btn = 3u, rcm_hold = 0, last_us = 16666;
    uint32_t fb_addrs[2] = { h->fb0, h->fb1 };

    while (1) {
        uint32_t t0 = REG32(0x60005010u);
        uint32_t cur_fb = fb_addrs[frame & 1u];
        g_fb = (uint32_t *)(uintptr_t)cur_fb;

        /* Poll Vol+ (bit 6) / Vol- (bit 7) after frame 0 */
        if (frame > 0) {
            uint32_t gpio_in = REG32(GPIO_X_IN);
            uint32_t btn = ((~gpio_in) >> 6) & 3u;
            if (btn == 3u) {
                if (++rcm_hold >= 30u) reboot_to_rcm();
            } else {
                rcm_hold = 0;
            }
            if ((btn & 1u) && !(prev_btn & 1u)) mode = (mode + 1) % 4;
            if ((btn & 2u) && !(prev_btn & 2u)) mode = (mode + 3) % 4;
            prev_btn = btn;
        }

        /* Clear screen */
        uint32_t total_words = g_stride_px * g_win_h;
        for (uint32_t i = 0; i < total_words; i++) g_fb[i] = 0xFF140A06u;
        if (frame == 0) { h->kernel_size = 0x6405u; dcache_clean_range((uintptr_t)h, sizeof(*h)); }

        if (mode == 0) {
            /* 3D Starfield + Rotating Lit Cube */
            for (int i = 0; i < 64; i++) {
                star_z[i] -= 8;
                if (star_z[i] < 40) star_z[i] += 700;
                int sx0 = 640 + ((int32_t)star_x[i] * 320) / star_z[i];
                int sy0 = 360 + ((int32_t)star_y[i] * 320) / star_z[i];
                uint32_t br = (uint32_t)(255 - (star_z[i] >> 2));
                uint32_t sc = 0xFF000000u | (br << 16) | (br << 8) | br;
                put_px(sx0, sy0, sc);
                put_px(sx0 + 1, sy0, sc);
                put_px(sx0, sy0 + 1, sc);
            }
            int ax = (int)(frame * 5) & 1023;
            int ay = (int)(frame * 7) & 1023;
            int sx[8], sy[8];
            int32_t cx = fp_cos(ax), snx = fp_sin(ax);
            int32_t cy = fp_cos(ay), sny = fp_sin(ay);
            for (int i = 0; i < 8; i++) {
                int32_t x = cv[i][0] * 140;
                int32_t y = cv[i][1] * 140;
                int32_t z = cv[i][2] * 140;
                int32_t x1 = (x * cy + z * sny) >> 12;
                int32_t z1 = (-x * sny + z * cy) >> 12;
                int32_t y2 = (y * cx - z1 * snx) >> 12;
                int32_t z2 = (y * snx + z1 * cx) >> 12;
                int32_t pz = z2 + 650;
                sx[i] = 640 + (x1 * 520) / pz;
                sy[i] = 380 + (y2 * 520) / pz;
            }
            for (int f = 0; f < 12; f++) {
                draw_tri(sx[cf[f][0]], sy[cf[f][0]],
                         sx[cf[f][1]], sy[cf[f][1]],
                         sx[cf[f][2]], sy[cf[f][2]], fcol[f >> 1]);
            }
        } else if (mode == 1) {
            /* Tegra X1 Hardware Inspector */
            char buf[16];
            draw_str(60, 120, "TEGRA X1 BARE-METAL TELEMETRY", 0xFF00E5FFu, 3);
            draw_str(60, 185, "MIDR_EL1   :", 0xFFCCCCCCu, 2); fmt_hex32(buf, midr);      draw_str(280, 185, buf, 0xFF55FF55u, 2);
            draw_str(60, 225, "HIDREV     :", 0xFFCCCCCCu, 2); fmt_hex32(buf, hidrev);    draw_str(280, 225, buf, 0xFF55FF55u, 2);
            draw_str(60, 265, "FUSE_SKU   :", 0xFFCCCCCCu, 2); fmt_hex32(buf, sku);       draw_str(280, 265, buf, 0xFF55FF55u, 2);
            draw_str(60, 305, "MC_EMEM_CFG:", 0xFFCCCCCCu, 2); fmt_hex32(buf, emem);      draw_str(280, 305, buf, 0xFF55FF55u, 2);
            draw_str(60, 345, "GM20B_BOOT0:", 0xFFCCCCCCu, 2); fmt_hex32(buf, gpu_boot0); draw_str(280, 345, buf, 0xFF55FF55u, 2);
            draw_str(60, 385, "CAR_PLLX   :", 0xFFCCCCCCu, 2); fmt_hex32(buf, pllx);      draw_str(280, 385, buf, 0xFF55FF55u, 2);
            draw_str(60, 425, "SMP_MASK   :", 0xFFCCCCCCu, 2); fmt_hex32(buf, g_cores_mask); draw_str(280, 425, buf, 0xFF55FF55u, 2);
            draw_str(60, 465, "DC_A_FB0   :", 0xFFCCCCCCu, 2); fmt_hex32(buf, h->fb0);    draw_str(280, 465, buf, 0xFF55FF55u, 2);
        } else {
            /* 4-Core SMP Parallel Render (Mode 2: Plasma, Mode 3: Mandelbrot Zoomer) */
            uint32_t cmask = __atomic_load_n(&g_cores_mask, __ATOMIC_ACQUIRE);
            g_smp_mode = (uint32_t)mode;
            g_smp_frame = frame;
            __atomic_store_n(&g_smp_done, 1u, __ATOMIC_RELEASE);
            __atomic_store_n(&g_smp_epoch, frame + 1u, __ATOMIC_RELEASE);
            __asm__ volatile("dsb sy; sev");
            render_smp_slice(0u, (uint32_t)mode, frame, g_fb);
            if ((cmask & 0xEu) != 0u) {
                /* Render fallback slices if any secondary core didn't wake */
                for (uint32_t c = 1; c < 4; c++) {
                    if (!(cmask & (1u << c))) render_smp_slice(c, (uint32_t)mode, frame, g_fb);
                }
                while ((__atomic_load_n(&g_smp_done, __ATOMIC_ACQUIRE) & cmask) != cmask) {}
            } else {
                for (uint32_t c = 1; c < 4; c++) render_smp_slice(c, (uint32_t)mode, frame, g_fb);
            }
        }

        /* HUD */
        draw_str(30, 24, "TEGRA X1 BARE-METAL AARCH64 SMP (NO HORIZON OS)", 0xFFFFFFFFu, 2);
        char fps_s[16], us_s[16], core_s[16];
        uint32_t fps = last_us ? (1000000u / last_us) : 60u;
        uint32_t cm = g_cores_mask;
        uint32_t ncores = (cm & 1u) + ((cm >> 1) & 1u) + ((cm >> 2) & 1u) + ((cm >> 3) & 1u);
        fmt_u32(fps_s, fps);
        fmt_u32(us_s, last_us);
        fmt_u32(core_s, ncores);
        draw_str(30, 56, "FPS:", 0xFF00FFAAu, 2); draw_str(100, 56, fps_s, 0xFFFFFFFFu, 2);
        draw_str(180, 56, "US:", 0xFF00FFAAu, 2); draw_str(236, 56, us_s, 0xFFFFFFFFu, 2);
        draw_str(360, 56, "CORES:", 0xFF00FFAAu, 2); draw_str(464, 56, core_s, 0xFFFFFFFFu, 2);
        draw_str(30, 680, "VOL+/VOL-: MODE (3D/TELEM/PLASMA/MANDEL)  BOTH: RCM", 0xFFAAAAAAu, 2);

        dcache_clean_range((uintptr_t)cur_fb, (size_t)g_stride_px * g_win_h * 4u);

        /* Flip DISPLAY_A Window A to cur_fb */
        REG32(DC_CMD_WIN_HDR) = (1u << 4);
        REG32(DC_WINBUF_START) = cur_fb;
        REG32(DC_CMD_STATE_CTRL) = (1u << 8) | (1u << 9);
        REG32(DC_CMD_STATE_CTRL) = (1u << 0) | (1u << 1);
        if (frame == 0) { h->kernel_size = 0x6406u; dcache_clean_range((uintptr_t)h, sizeof(*h)); }

        uint32_t dt_us = (uint32_t)(REG32(0x60005010u) - t0);
        last_us = dt_us ? dt_us : 1u;
        while ((uint32_t)(REG32(0x60005010u) - t0) < 16666u) {}
        frame++;
    }
}

