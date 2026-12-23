#include <stddef.h>
#include <stdint.h>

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

void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else if (d > s) {
        d += n; s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}

size_t strlen(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

int strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

/* Simple bump allocator in DRAM at 0x84000000 */
static uintptr_t g_heap = 0x84000000ULL;
void *malloc(size_t size) {
    size = (size + 15ULL) & ~15ULL;
    void *p = (void *)g_heap;
    g_heap += size;
    return p;
}
void *calloc(size_t nmemb, size_t size) {
    size_t tot = nmemb * size;
    void *p = malloc(tot);
    memset(p, 0, tot);
    return p;
}
void free(void *ptr) { (void)ptr; }

uint8_t tape_read_bit(void *cpu) { (void)cpu; return 0; }
void tape_write_bit(void *cpu, uint8_t bit) { (void)cpu; (void)bit; }

