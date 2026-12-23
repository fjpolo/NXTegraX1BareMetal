#pragma once
#include <stddef.h>
void *malloc(size_t size);
void *calloc(size_t nmemb, size_t size);
void free(void *ptr);
static inline void exit(int code) { (void)code; while (1) {} }
static inline int abs(int x) { return x < 0 ? -x : x; }

