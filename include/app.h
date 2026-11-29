#ifndef APP_H
#define APP_H

#include <stdint.h>
#include "game.h"

enum Screen {
    HOME, LOAD, CHOICE, READY, PLAY, REWIND, FAIL, CLEAR,
    ENDING, QUIT, NEWCHECK, BAD, REPLAY, NOTICE, SPLASH
};

#define APP_SPLASH_MS 3200
#define APP_SPLASH_READY_MS 400

/* 게임 전체 상태 (src/game/flow.c 에 하나만 둔다) */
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
    int64_t splash_started;
    int splash_elapsed;
    enum Screen splash_next;
} App;

extern App app;

/* 두 화면 공통 (src/game/flow.c) */

/* 맵과 저장 파일을 읽고 첫 화면을 정한다. 맵을 읽지 못하면 0 */
int app_boot(void);

/* 초기화 성공 후 시작 연출. 완료되면 원래 첫 화면으로 자동 전환한다. */
void app_begin_splash(int64_t now_ms);

/* 플레이·리플레이 중이면 now_ms까지 밀린 틱을 진행한다. */
void app_advance(int64_t now_ms);

/* 멈췄다가 다시 시작할 때 기준 시각과 누른 키를 초기화한다. */
void app_pause(void);

void app_message(const char *s, enum Screen next);

/* 리플레이가 끝까지 재생됐을 때의 안내. 화면은 크게 보여 주고 Esc는 받지 않는다. */
#define APP_REPLAY_DONE "REPLAY COMPLETE"
int app_replay_done(void);

/* n번 스테이지가 진행 중인지(스테이지 선택의 PLAYING). 마지막 스테이지를 깬 직후는 아니다. */
int app_playing(int n);

/* 시작 메뉴에서 연 종료 확인인지. 이때는 메뉴 자리에 크게 묻는다. */
int app_quit_on_home(void);

/*
 * 키 값은 화면 종류와 상관없이 Enter '\n', Esc 27, 그 밖에는 문자다.
 * 뗌 신호가 없는 입력은 app_input, 있는 입력은 app_key_down과 app_key_up을 쓴다.
 */
void app_input(int c);
void app_key_down(int c);
void app_key_up(int c);

/* 2D 터미널 전용 (src/ui/app.c) */
void app_paint(void);
void app_terminal_key(int c);

#endif
