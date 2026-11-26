#ifndef CLOCK_H
#define CLOCK_H

#include <stdint.h>

#define TICK_MS 100

/* 단조 시계 기준 현재 시각(ms) */
int64_t clock_now_ms(void);

#endif
