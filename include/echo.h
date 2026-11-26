#ifndef ECHO_H
#define ECHO_H

#include "sim.h"
#include <sys/types.h>

typedef struct {
    pid_t pid;
    int request, reply;
    int pending_tick;   /* -1이면 다음 요청을 보낼 수 있다 */
} EchoWorker;

typedef struct {
    EchoWorker workers[ROUNDS - 1];
} EchoPool;

/* pool은 처음에 0으로 초기화한다. 빈 슬롯은 부모가 기록에서 읽는다. */
void echo_start(EchoPool *pool, const Game *g);
void echo_actions(EchoPool *pool, const Game *g, Action actions[]);
void echo_stop(EchoPool *pool);

#endif
