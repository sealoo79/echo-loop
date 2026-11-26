#ifndef STORE_H
#define STORE_H

#include "game.h"

int store_init(void);
int load_save(Save *s);
int put_save(const Save *s);
int put_track(const Game *g, int r);
int get_track(Game *g, int r);
void trim(int id, int from);
int put_replay(const Game *g);
int get_replay(Game *g, Track *t);
void backup_save(void);

#endif
