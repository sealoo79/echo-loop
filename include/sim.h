#ifndef SIM_H
#define SIM_H

#include "game.h"

typedef char Action;

/* 회차를 시작하고 다음 회차의 시작 위치를 보여 주는 시간: 50틱(5초) */
#define NEXT_START_TICKS 50

/* C 발판의 첫 도착부터 마지막 도착까지 허용하는 틱 차이 */
#define C_SYNC_TICKS 3

/* r 회차(0부터)의 시작 위치. 맵에 따로 정하지 않았으면 @ */
Pos start_of(const Map *m, int r);

/* r 회차 시작 상태로 되돌린다. r 이후 회차의 기록은 비운다. */
void reset_loop(Game *g, int r);

/* echo[i]는 i회차의 이번 틱 입력이다. 첫 회차에는 NULL을 전달할 수 있다. */
void step(Game *g, Action player, const Action echo[]);

/* 기록 가능한 행동 값인지 ('.', w a s d k) */
int is_action(int c);

#endif
