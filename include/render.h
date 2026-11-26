#ifndef RENDER_H
#define RENDER_H

#include "game.h"

/* 상단 상태줄, 맵, 왼쪽 패널, 하단 범례를 그린다 */
void draw_field(const Game *g, const char *hint, int rewinds);

#endif
