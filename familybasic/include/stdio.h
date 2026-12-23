#pragma once
#include <stddef.h>
typedef struct { int dummy; } FILE;
#define stderr ((FILE*)0)
#define stdout ((FILE*)0)
static inline int fprintf(FILE *f, const char *fmt, ...) { (void)f; (void)fmt; return 0; }
static inline int printf(const char *fmt, ...) { (void)fmt; return 0; }
static inline int snprintf(char *s, size_t n, const char *fmt, ...) { (void)n; (void)fmt; if (s && n) s[0]=0; return 0; }
static inline FILE *fopen(const char *p, const char *m) { (void)p; (void)m; return (FILE*)0; }
static inline size_t fread(void *p, size_t s, size_t c, FILE *f) { (void)p; (void)s; (void)c; (void)f; return 0; }
static inline size_t fwrite(const void *p, size_t s, size_t c, FILE *f) { (void)p; (void)s; (void)c; (void)f; return 0; }
static inline int fclose(FILE *f) { (void)f; return 0; }

