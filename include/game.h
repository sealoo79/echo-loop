#ifndef GAME_H
#define GAME_H

#include <stdint.h>

#define LEVELS 5    /* 스테이지 수 */
#define ROUNDS 5    /* 최대 회차 상한 */
#define TICKS 250   /* 회차 길이 상한(틱) */
#define PLATES 6    /* 발판·문 최대 개수 */
#define BOXES 4     /* 상자 최대 개수 */

typedef struct {
    int x, y;
} Pos;

/* 맵 파일 하나의 내용 */
typedef struct {
    char name[48];
    char tile[18][61];
    int id, w, h;
    int limit;              /* 제한 시간(틱) */
    int max;                /* 최대 회차 */
    int np;                 /* 발판 수 */
    int required[PLATES];   /* 발판별 필요 틱 */
    int gate[PLATES];       /* 발판별 연결된 문 번호 */
    Pos generator;           /* (0,0)이면 발전소 없음 */
    Pos start, goal, plate[PLATES];
    Pos round_start[ROUNDS];    /* 회차별 시작 위치. (0,0)이면 start를 쓴다 */
    int nb;                 /* 상자 수 */
    Pos box[BOXES];         /* 상자의 처음 위치 */
    uint32_t hash;          /* 맵 파일 FNV-1a 해시 */
} Map;

/* 한 회차의 행동 기록 (틱마다 1바이트) */
typedef struct {
    int n;
    char keys[TICKS];
} Track;

typedef struct {
    const Map *m;
    int round, tick, won;
    int power_until, ready_at; /* 가동 종료 틱, 다음 K가 가능한 틱 */
    Pos actor[ROUNDS];      /* actor[round] = 지금의 플레이어, 그 앞은 Echo */
    int charge[PLATES];
    int plate_since[PLATES]; /* 이번 점유를 시작한 틱 + 1. 비어 있으면 0 */
    int open[PLATES];
    Pos box[BOXES];
    int held[BOXES];        /* 상자를 든 사람 번호 + 1. 0이면 바닥에 놓여 있음 */
    Track track[ROUNDS];
} Game;

/* 저장 파일에 기록하는 진행 상황 */
typedef struct {
    int stage;              /* 현재 스테이지 */
    int done;               /* 현재 스테이지에서 끝난 회차 수 */
    int finished;           /* 클리어한 스테이지 수 */
    int rewinds[LEVELS];    /* 스테이지별 되돌리기 횟수 */
    int current;            /* 현재 스테이지의 되돌리기 횟수 */
} Save;

#endif
