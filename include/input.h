#ifndef INPUT_H
#define INPUT_H

#include <curses.h>

/* 확장 키보드 이벤트 코드 시작값: EVENT_BASE + 3*키 + (이벤트-1) */
#define EVENT_BASE (KEY_MAX + 1)

void input_setup_events(void);
void input_restore_keyboard(void);

/* 누르고 있는 이동 키 중 가장 최근 것, 없으면 '.' */
char input_held_action(void);
void input_hold(int action);
void input_release(int action);
void input_clear_held(void);

#endif
