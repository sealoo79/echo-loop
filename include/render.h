#ifndef RENDER_H
#define RENDER_H

#include "game.h"

/* 난이도 level(1~5)만큼 채운 별 다섯 칸. 별이 1칸이 아닌 터미널에서는 *와 - */
const char *difficulty_stars(int level);

/* 상단 상태줄, 맵, 왼쪽 패널, 하단 범례를 그린다 */
void draw_field(const Game *g, const char *hint, int rewinds);

#endif
