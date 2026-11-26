#ifndef SIM_H
#define SIM_H

#include "game.h"

/* r 회차 시작 상태로 되돌린다. r 이후 회차의 기록은 비운다. */
void reset_loop(Game *g, int r);

/* 한 틱 진행: 플레이어 → Echo(회차 순) → 발판·문 → 출구 판정 */
void step(Game *g, char c);

/* 기록 가능한 행동 값인지 ('.', w a s d q e z c k) */
int is_action(int c);

#endif
