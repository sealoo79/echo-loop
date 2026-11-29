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

/* 여러 도형을 한 번에 반투명하게 합성한다. begin/end는 짝을 맞춰 호출한다. */
void gfx_begin_group(void);
void gfx_end_group(double opacity);

/* 뒤가 비치는 사각형. opacity는 0(투명)에서 1(불투명) 사이 */
void gfx_veil(double x, double y, double w, double h, unsigned color, double opacity);

/* (x, y)는 첫 글자의 기준선 왼쪽 끝. 글자는 모두 STAGE 표시와 같은 굵은 sans 글꼴이다.
   bold 값은 글꼴을 바꾸지 않는다. */
void gfx_text(double x, double y, double size, unsigned color, const char *s, int bold);

/* 같은 글꼴로 그렸을 때 s의 폭. 가운데·오른쪽 정렬에 쓴다. */
double gfx_text_width(double size, const char *s);

/* 시작 로고를 가로세로 비율에 맞춰 그린다. opacity는 0~1. 창이 구현한다. */
void gfx_logo(double x, double y, double w, double h, double opacity);

/* 장면(src/gui/scene.c)이 구현한다. app 상태를 읽어 한 화면 전체를 그린다. */
void scene_paint(void);

#endif
