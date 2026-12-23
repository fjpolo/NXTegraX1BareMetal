#pragma once
typedef struct { int mute; } gfx_con_t;
extern gfx_con_t gfx_con;
void gfx_printf(const char *fmt, ...);
#define EPRINTF(...) do {} while (0)
#define EPRINTFARGS(...) do {} while (0)
