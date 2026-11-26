#ifndef INPUT_H
#define INPUT_H

#include <curses.h>

/* 확장 키보드 이벤트 코드 시작값: EVENT_BASE + 3*키 + (이벤트-1) */
#define EVENT_BASE (KEY_MAX + 1)

void input_setup_events(void);
void input_restore_keyboard(void);

/*
 * 키 입력이 들어오거나 timeout_ms가 지날 때까지 poll()로 기다린다.
 * 1 입력 있음, 0 시간 초과, -1 시그널로 깨어남
 */
int input_wait(int timeout_ms);

/* 누르고 있는 이동 키 중 가장 최근 것, 없으면 '.' */
char input_held_action(void);
void input_hold(int action);
void input_release(int action);
void input_clear_held(void);

#endif
