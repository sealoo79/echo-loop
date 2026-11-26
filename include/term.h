#ifndef TERM_H
#define TERM_H

/* curses 초기화, 색, 시그널 등록 */
void term_init(void);

/* 터미널을 원래 상태로 되돌린다 */
void term_end(void);

/* SIGINT·SIGTERM을 받았는지 */
int term_interrupted(void);

#endif
