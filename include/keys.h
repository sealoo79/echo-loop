#ifndef KEYS_H
#define KEYS_H

/* 누르고 있는 이동 키. 터미널과 창 화면이 함께 쓴다. */
void keys_down(int key);
void keys_up(int key);
void keys_clear(void);

/* 누르고 있는 키 중 가장 최근 것, 없으면 '.' */
char keys_action(void);

#endif
