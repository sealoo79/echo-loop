#ifndef MAP_INTERNAL_H
#define MAP_INTERNAL_H

#include "game.h"

/* 검사 도구와 테스트도 게임과 같은 파서를 사용한다. 실패 시 m은 유지된다. */
int map_read_file(Map *m, const char *path, int id);

#endif
