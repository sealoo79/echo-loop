#ifndef STORE_H
#define STORE_H

#include "game.h"

int store_init(void);

/*
 * save/ 폴더를 이 게임이 쓰도록 잠근다. 다른 게임이 켜져 있으면 0을 돌려주고,
 * 그 뒤로 store_init과 저장 함수들은 파일을 바꾸지 않고 실패한다.
 */
int store_lock(void);
/* 잠금을 푼다. 프로세스가 끝날 때는 자동으로 풀린다. */
void store_unlock(void);

int load_save(Save *s);
int put_save(const Save *s);
int put_track(const Game *g, int r);
int get_track(Game *g, int r);
void trim(int id, int from);
int put_replay(const Game *g);
int get_replay(Game *g, Track *t);
void backup_save(void);

#endif
