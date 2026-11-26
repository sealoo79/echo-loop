#ifndef SIM_H
#define SIM_H

#include "game.h"

typedef char Action;

/* r 회차 시작 상태로 되돌린다. r 이후 회차의 기록은 비운다. */
void reset_loop(Game *g, int r);

/* echo[i]는 i회차의 이번 틱 입력이다. 첫 회차에는 NULL을 전달할 수 있다. */
void step(Game *g, Action player, const Action echo[]);

/* 기록 가능한 행동 값인지 ('.', w a s d q e z c k) */
int is_action(int c);

#endif
