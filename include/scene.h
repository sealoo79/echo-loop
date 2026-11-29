#ifndef SCENE_API_H
#define SCENE_API_H

/* 2.5D 화면의 논리 크기. 창 크기에 맞춰 비율을 유지해 늘리거나 줄인다. */
#define SCENE_W 1280
#define SCENE_H 760

/*
 * 아래 그리기 함수는 창(src/gui/window.c)이 구현한다.
 * 좌표는 논리 화면 기준(왼쪽 위가 0,0), 색은 0xRRGGBB
 */

/* xy는 x0, y0, x1, y1, ... 순서의 꼭짓점 n개. 안쪽을 채운다. */
void gfx_polygon(const double *xy, int n, unsigned color);

/* 왼쪽 위 (x, y), 크기 w × h인 사각형 안을 채우는 타원 */
void gfx_oval(double x, double y, double w, double h, unsigned color);

/* (x, y)는 첫 글자의 기준선 왼쪽 끝. bold면 제목용 굵은 글꼴, 아니면 고정폭 글꼴 */
void gfx_text(double x, double y, double size, unsigned color, const char *s, int bold);

/* 시작 로고를 가로세로 비율에 맞춰 그린다. opacity는 0~1. 창이 구현한다. */
void gfx_logo(double x, double y, double w, double h, double opacity);

/* 장면(src/gui/scene.c)이 구현한다. app 상태를 읽어 한 화면 전체를 그린다. */
void scene_paint(void);

#endif
