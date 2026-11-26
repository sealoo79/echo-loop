#ifndef APP_H
#define APP_H

#include <stdint.h>
#include "game.h"

enum Screen {
    HOME, LOAD, CHOICE, READY, PLAY, REWIND, FAIL, CLEAR,
    ENDING, QUIT, NEWCHECK, BAD, REPLAY, NOTICE
};

/* 게임 전체 상태 (src/ui/app.c 에 하나만 둔다) */
typedef struct {
    enum Screen screen, prev, back, after;
    Map maps[LEVELS];
    Game g;
    Track movie;            /* 리플레이로 재생 중인 마지막 회차 */
    Save save;
    int exists;             /* 저장 파일이 있는지 */
    int pick;               /* LOAD·REPLAY에서 고른 스테이지 */
    int closed;
    int storage_ok;         /* 저장 쓰기가 가능한지 */
    char pending;           /* 이번 틱에 들어온 행동 */
    char notice[90];
    int64_t due;            /* 다음 틱 시각(ms) */
} App;

extern App app;

void app_message(const char *s, enum Screen next);
void app_paint(void);
void app_input(int c);

#endif
