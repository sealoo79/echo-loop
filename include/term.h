#ifndef TERM_H
#define TERM_H

#define TERM_MIN_W 80
#define TERM_MIN_H 24

/* curses 초기화, 색, 시그널 등록. 종료 시 터미널 복구도 등록한다. */
void term_init(void);

/* 터미널을 원래 상태로 되돌린다. 여러 번 불러도 안전하다. */
void term_end(void);

/* SIGINT·SIGTERM을 받았는지 */
int term_interrupted(void);

/* SIGWINCH를 받았으면 실제 크기를 읽어 curses에 반영하고 1을 돌려준다 */
int term_take_resize(void);

/* 터미널이 80x24 이상인지 (ioctl로 직접 확인) */
int term_size_ok(void);

#endif
