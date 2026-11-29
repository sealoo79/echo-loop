#include "app.h"
#include "scene.h"
#include "sim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BG 0x07111d
#define INK 0xeaf5f6
#define MUTED 0x92aaba
#define MINT 0x76f5d6
#define LINE 0x263d50
#define BOX 0xb98a4e
#define NEXT_START 0xffd166
#define GRAY 0x66737d

typedef struct { double x, y; } Point;
typedef struct { double scale, x, y; } View;
typedef struct { int x, y, depth; } Cell;

static const unsigned echo_color[ROUNDS-1] = {0x59d8d0, 0xd894ed, 0x699af5, 0xf17b83};

static void quad(Point a, Point b, Point c, Point d, unsigned color)
{
    double xy[] = {a.x, a.y, b.x, b.y, c.x, c.y, d.x, d.y};
    gfx_polygon(xy, 4, color);
}

static void rect(double x, double y, double w, double h, unsigned color)
{
    quad((Point){x,y}, (Point){x+w,y}, (Point){x+w,y+h}, (Point){x,y+h}, color);
}

/* 중심 (x, y), 반지름 r인 별. 글꼴에 별 글자가 없어 도형으로 그린다. */
static void star(double x, double y, double r, unsigned color)
{
    static const double unit[] = {
        0,-1, 0.2469,-0.3398, 0.9511,-0.3090, 0.3994,0.1298, 0.5878,0.8090,
        0,0.42, -0.5878,0.8090, -0.3994,0.1298, -0.9511,-0.3090, -0.2469,-0.3398
    };
    double xy[20];
    for (int i = 0; i < 20; i += 2) {
        xy[i] = x + unit[i]*r;
        xy[i+1] = y + unit[i+1]*r;
    }
    gfx_polygon(xy,10,color);
}

/* 난이도 별 다섯 칸. 첫 별의 중심이 (x, y). level개는 채우고 나머지는 속을 비운다. */
static void stars(double x, double y, double r, int level, unsigned color, unsigned back)
{
    for (int i = 0; i < LEVELS; i++) {
        star(x + i*r*2.4,y,r,color);
        if (i >= level) star(x + i*r*2.4,y,r*0.62,back);
    }
}

static unsigned shade(unsigned color, unsigned percent)
{
    unsigned r = ((color >> 16) & 255) * percent / 100;
    unsigned g = ((color >> 8) & 255) * percent / 100;
    unsigned b = (color & 255) * percent / 100;
    return (r << 16) | (g << 8) | b;
}

static Point project(const View *v, double x, double y, double z)
{
    return (Point){v->x + (x - 0.62*y)*v->scale,
                   v->y + (0.24*x + 0.54*y - z)*v->scale};
}

static void surface(const View *v, double x, double y, double w, double h,
                    double z, unsigned color)
{
    quad(project(v,x,y,z), project(v,x+w,y,z), project(v,x+w,y+h,z),
         project(v,x,y+h,z), color);
}

static void block(const View *v, double x, double y, double w, double h,
                  double bottom, double top, unsigned color)
{
    quad(project(v,x,y+h,top), project(v,x+w,y+h,top), project(v,x+w,y+h,bottom),
         project(v,x,y+h,bottom), shade(color,60));
    quad(project(v,x+w,y,top), project(v,x+w,y+h,top), project(v,x+w,y+h,bottom),
         project(v,x+w,y,bottom), shade(color,43));
    surface(v,x,y,w,h,top,color);
}

static void actor(const View *v, int x, int y, unsigned color)
{
    Point p = project(v,x+0.5,y+0.5,0);
    gfx_oval(p.x-v->scale*0.32,p.y-v->scale*0.10,v->scale*0.64,v->scale*0.20,0x101f2b);
    block(v,x+0.28,y+0.28,0.44,0.44,0,0.28,shade(color,75));
    block(v,x+0.19,y+0.19,0.62,0.62,0.28,0.85,color);
    quad(project(v,x+0.27,y+0.82,0.67),project(v,x+0.70,y+0.82,0.67),
         project(v,x+0.70,y+0.82,0.48),project(v,x+0.27,y+0.82,0.48),0x182c3d);
}

/* 시작 위치를 알려 줄 다음 회차(0부터). 5초가 지났거나 마지막 회차, 리플레이면 0 */
static int next_round(const Game *g)
{
    if (app.screen == REPLAY || app.screen == CHOICE || app_replay_done() ||
        g->tick >= NEXT_START_TICKS || g->round + 1 >= g->m->max)
        return 0;
    return g->round + 1;
}

static int wall_at(const Map *m, int x, int y)
{
    if (x < 0 || y < 0 || x >= m->w || y >= m->h) return 0;
    char c = m->tile[y][x];
    return c == '#' || (c >= 'A' && c < 'A'+PLATES);
}

static void tile(const Game *g, const View *v, int x, int y)
{
    const Map *m = g->m;
    char c = m->tile[y][x];
    static const unsigned floor_color[] = {0x263c48,0x2a404b,0x233845};
    surface(v,x+0.015,y+0.015,0.97,0.97,0,floor_color[(x*7+y*11)%3]);
    if (c == '#') {
        double height = (!x || !y || x == m->w-1 || y == m->h-1) ? 0.22 : 0.58;
        block(v,x+0.02,y+0.02,0.96,0.96,0,height,0x587487);
        surface(v,x+0.10,y+0.10,0.75,0.045,height+0.01,0x87a5ad);
    } else if (c >= 'a' && c < 'a'+m->np) {
        int i = c-'a';
        unsigned color = g->charge[i] >= m->required[i] ? MINT : 0xc59159;
        block(v,x+0.08,y+0.08,0.84,0.84,0,0.10,shade(color,65));
        surface(v,x+0.16,y+0.16,0.68,0.68,0.11,color);
    } else if (c >= 'A' && c < 'A'+PLATES) {
        int open = g->open[c-'A'];
        int horizontal = wall_at(m,x-1,y) + wall_at(m,x+1,y) >
                         wall_at(m,x,y-1) + wall_at(m,x,y+1);
        surface(v,x+0.05,y+0.05,0.9,0.9,0.02,open ? 0x358779 : 0x914d50);
        if (open) {
            if (horizontal) {
                block(v,x+0.06,y+0.40,0.16,0.20,0,0.25,MINT);
                block(v,x+0.78,y+0.40,0.16,0.20,0,0.25,MINT);
            } else {
                block(v,x+0.40,y+0.06,0.20,0.16,0,0.25,MINT);
                block(v,x+0.40,y+0.78,0.20,0.16,0,0.25,MINT);
            }
        } else if (horizontal) {
            block(v,x+0.05,y+0.40,0.90,0.20,0,0.94,0xe49a88);
        } else {
            block(v,x+0.40,y+0.05,0.20,0.90,0,0.94,0xe49a88);
        }
    } else if (c == '&') {
        block(v,x+0.1,y+0.1,0.8,0.8,0,0.45,0xb78948);
        surface(v,x+0.25,y+0.25,0.5,0.5,0.46,g->tick < g->power_until ? MINT : INK);
    } else if (c == '!') {
        surface(v,x+0.1,y+0.1,0.8,0.8,0.03,0x609c87);
        Point p = project(v,x+0.5,y+0.5,0);
        double s = v->scale;
        rect(p.x,p.y-s,0.05*s,s,INK);
        quad((Point){p.x+0.05*s,p.y-s},(Point){p.x+0.55*s,p.y-0.94*s},
             (Point){p.x+0.40*s,p.y-0.72*s},(Point){p.x+0.05*s,p.y-0.76*s},MINT);
    }
    /* 다음 회차의 시작 칸 */
    int next = next_round(g);
    if (next) {
        Pos p = start_of(m, next);
        if (p.x == x && p.y == y)
            surface(v,x+0.10,y+0.10,0.80,0.80,0.015,NEXT_START);
    }
    /* 바닥에 놓인 상자 */
    for (int b = 0; b < m->nb && b < BOXES; b++)
        if (!g->held[b] && g->box[b].x == x && g->box[b].y == y)
            block(v,x+0.20,y+0.20,0.60,0.60,0,0.50,BOX);
    /* 지금의 플레이어, 그다음 최근 Echo 순으로 한 명만 보인다. */
    int top = -1;
    for (int i = 0; i <= g->round && i < ROUNDS; i++)
        if (g->actor[i].x == x && g->actor[i].y == y) top = i;
    if (top >= 0) actor(v,x,y,top == g->round ? 0xf1f5f6 : echo_color[top]);
    /* 든 상자는 든 사람 머리 위에 */
    for (int b = 0; b < m->nb && b < BOXES; b++)
        if (g->held[b] && g->box[b].x == x && g->box[b].y == y)
            block(v,x+0.27,y+0.27,0.46,0.46,0.88,1.22,BOX);
}

static int depth_order(const void *a, const void *b)
{
    const Cell *left = a, *right = b;
    if (left->depth != right->depth) return left->depth - right->depth;
    return left->x - right->x;
}

static void board(const Game *g)
{
    const Map *m = g->m;
    double width = m->w + 0.62*m->h;
    double height = 0.24*m->w + 0.54*m->h + 1.5;
    /* 상단 선(y 100)과 하단 선(y 660) 사이, 왼쪽 ELEMENTS를 가리지 않는 크기 */
    double scale = 1080/width;
    if (scale > 500/height) scale = 500/height;
    if (scale > 40) scale = 40;
    View v = {scale, SCENE_W/2.0-(m->w-0.62*m->h)*scale/2,
              130+1.15*scale+(500-height*scale)/2};
    block(&v,0,0,m->w,m->h,-0.25,-0.02,0x284655);
    Cell cells[60*18];
    int n = 0;
    for (int y = 0; y < m->h; y++) {
        for (int x = 0; x < m->w; x++) {
            cells[n++] = (Cell){x,y,24*x+54*y};
        }
    }
    qsort(cells,(size_t)n,sizeof cells[0],depth_order);
    for (int i = 0; i < n; i++) tile(g,&v,cells[i].x,cells[i].y);
    /* 앞 벽에 가려지지 않게 글자는 맵을 다 그린 뒤 위에 띄운다. 맵이 보이는 대기·플레이 화면에만 넣는다. */
    int next = next_round(g);
    if (next && (app.screen == PLAY || app.screen == READY)) {
        Pos p = start_of(m, next);
        Point at = project(&v,p.x+0.5,p.y+0.5,1.35);
        char label[24];     /* "NEXT " 뒤에 가장 긴 int가 와도 들어가는 크기 */
        snprintf(label,sizeof label,"NEXT %d",next+1);
        gfx_text(at.x-gfx_text_width(15,label)/2,at.y,15,NEXT_START,label,1);
    }
}

/* 조작 안내는 직접 조작하는 게임 화면에서만 보여 준다. 다른 창에서는 키의 뜻이 다르다. */
static int in_game(void)
{
    return app.screen == PLAY || app.screen == READY ||
           app.screen == REWIND || app.screen == FAIL;
}

static void full_line(double y, double size, unsigned color, const char *text, int bold)
{
    gfx_text((SCENE_W - gfx_text_width(size,text)) / 2, y, size, color, text, bold);
}

/* ELEMENTS 한 줄: 색 네모와 이름. y를 다음 줄로 옮긴다. */
static void element(int *y, unsigned color, const char *name)
{
    rect(40,*y-11,10,10,color);
    gfx_text(60,*y,15,color,name,0);
    *y += 24;
}

/* 맵 영역 왼쪽 위에 세로로 쓰는 범례. 이 스테이지에 나오는 것만 보여 준다. */
static void elements(const Game *g)
{
    gfx_text(40,128,13,MUTED,"ELEMENTS",1);
    int y = 156;
    element(&y,INK,"PLAYER");
    /* 이 스테이지에 나올 수 있는 Echo만 (최대 회차 - 1) */
    for (int i = 0; g && i < g->m->max-1 && i < ROUNDS-1; i++) {
        char name[16];
        snprintf(name,sizeof name,"ECHO %d",i+1);
        element(&y,echo_color[i],name);
    }
    element(&y,MINT,"EXIT FLAG");
    if (g && g->m->generator.x) {
        const char *state = g->tick < g->power_until ? "POWER ON" :
                            g->tick < g->ready_at ? "COOLING" : "POWER READY";
        element(&y,0xb78948,state);
    }
    if (g && g->m->nb) element(&y,BOX,"BOX");
    if (g && next_round(g)) element(&y,NEXT_START,"NEXT START");
}

static void hud(const Game *g)
{
    char text[160];
    if (g) {
        const Map *m = g->m;
        /* 왼쪽 스테이지 번호, 가운데 남은 시간(초:1/100초), 오른쪽 되돌리기와 회차 */
        snprintf(text,sizeof text,"STAGE %d",m->id);
        gfx_text(40,56,28,INK,text,1);
        int left = m->limit-g->tick;
        if (left < 0) left = 0;
        if (left > m->limit) left = m->limit;
        /* 초:1/100초. 한 틱이 0.1초라 뒤 두 자리는 10 단위로 바뀐다. */
        if (app.screen == READY)
            snprintf(text,sizeof text,"[ENTER] START");
        else if (app.screen == REWIND)
            snprintf(text,sizeof text,"PAUSE");
        else
            snprintf(text,sizeof text,"%02d:%02d",left/10%100,left%10*10);
        full_line(62,36,MINT,text,0);
        /* 선택창에서는 새로 시작할 때의 값(0) */
        int rewinds = app.screen == REPLAY && app.pick >= 1 && app.pick <= LEVELS
                      ? app.save.rewinds[app.pick-1]
                      : app.screen == CHOICE ? 0 : app.save.current;
        snprintf(text,sizeof text,"REWIND %d        LOOP %d/%d",rewinds,g->round+1,m->max);
        /* 되돌리기 횟수가 아주 커도 화면 밖으로 나가지 않게 오른쪽을 조금 띄운다. */
        gfx_text(1232-gfx_text_width(16,text),56,16,MUTED,text,0);
        rect(40,98,1200,2,LINE);
        if (m->limit > 0) rect(40,98,1200.0*left/m->limit,2,MINT);
    }
    /* 리플레이 재생과 완료 화면에는 하단의 조작 안내와 그 위의 선이 없다. */
    if (app.screen != REPLAY && !app_replay_done())
        rect(40,660,1200,1,LINE);
    elements(g);
    if (in_game()) {
        /* 되돌리기 화면의 Esc는 취소, 그 밖의 게임 화면에서는 스테이지 선택 */
        /* 글자 간격이 좁은 글꼴이라 항목 사이를 넓게 띄운다. */
        snprintf(text,sizeof text,"[WASD] MOVE     [ENTER] START     [P] REWIND     [O] END LOOP     [ESC] %s%s",
                 app.screen == REWIND ? "CANCEL" : "STAGES",
                 g && g->m->generator.x ? "     [K] POWER" : g && g->m->nb ? "     [K] BOX" : "");
        full_line(698,17,INK,text,0);
    }
}

/* 안내창은 화면 가운데에 있다. 제목과 문구 묶음을 창의 가로세로 가운데에 둔다. */
/* 화면 가운데의 안내창 바탕 */
static void frame(void)
{
    rect(280,197,720,366,0x0d1d2a);
    rect(280,197,720,3,MINT);
}

/* TIME OVER, CLEAR, REPLAY COMPLETE: 큰 제목과 그 아래 Enter 안내 */
static void announce(const char *title, double size)
{
    frame();
    full_line(379,size,MINT,title,1);
    full_line(439,22,INK,"Press to [ENTER]",0);
}

/* 클리어한 스테이지를 다시 고른 창: 큰 스테이지 번호, 왼쪽을 맞춘 선택지, 아래에 뒤로 */
static void choice(void)
{
    static const char *const item[] = {"[1] CONTINUE", "[2] REPLAY"};
    frame();
    char title[24];
    snprintf(title,sizeof title,"STAGE %d",app.pick);
    full_line(320,64,MINT,title,1);
    double width = 0;
    for (int i = 0; i < 2; i++)
        if (gfx_text_width(30,item[i]) > width) width = gfx_text_width(30,item[i]);
    for (int i = 0; i < 2; i++)
        gfx_text((SCENE_W-width)/2,390+i*48,30,INK,item[i],0);
    full_line(500,20,MUTED,"[ESC] BACK",0);
}

/* right[i]가 있으면 그 줄은 두 열(사이에 난이도 별 level[i])로, 없으면 가운데에 쓴다. */
static void panel(const char *const *line, const char *const *right, const int *level, int n)
{
    frame();
    /* 묶음 높이: 제목 18 + 제목과 첫 줄 사이 56 + 줄 간격 32 + 글자 아래 4 */
    double height = 78 + (n-1)*32, top = 197 + (366-height)/2;
    full_line(top+18,24,MINT,"ECHO LOOP",1);
    for (int i = 0; i < n; i++) {
        if (right[i]) {
            gfx_text(420,top+74+i*32,16,INK,line[i],0);
            stars(480,top+68+i*32,9,level[i],INK,0x0d1d2a);
            gfx_text(690,top+74+i*32,16,INK,right[i],0);
        } else if (line[i][0]) {
            full_line(top+74+i*32,16,INK,line[i],0);
        }
    }
}

/* 되돌리기 창: 뒤의 맵이 20% 비치는 창 가운데에 전체 회차.
   돌아갈 수 있는 회차(지금 회차까지)는 흰색, 그 뒤는 회색 */
static void rewind_panel(void)
{
    if (!app.g.m) return;
    int n = app.g.m->max < ROUNDS ? app.g.m->max : ROUNDS;
    double size = 32, gap = 28, width = (n-1)*gap, wide[ROUNDS];
    char text[ROUNDS][24];
    for (int i = 0; i < n; i++) {
        snprintf(text[i],sizeof text[i],"[LOOP %d]",i+1);
        wide[i] = gfx_text_width(size,text[i]);
        width += wide[i];
    }
    double x = (SCENE_W-width)/2;
    /* 맵 가운데(화면 가운데)에, 왼쪽 ELEMENTS 목록은 덮지 않는 폭 */
    gfx_veil(190,250,900,260,0x0d1d2a,0.8);
    rect(190,250,900,3,MINT);
    for (int i = 0; i < n; i++) {
        gfx_text(x,391,size,i <= app.g.round ? INK : GRAY,text[i],0);
        x += wide[i] + gap;
    }
}

static void menu(void)
{
    if (app.screen == PLAY || app.screen == REPLAY || app.screen == READY) return;
    if (app.screen == REWIND) {
        rewind_panel();
        return;
    }
    if (app.screen == FAIL || app.screen == CLEAR) {
        announce(app.screen == FAIL ? "TIME OVER" : "CLEAR",64);
        return;
    }
    if (app_replay_done()) {
        announce(APP_REPLAY_DONE,56);    /* 긴 제목도 창 안에 */
        return;
    }
    if (app.screen == CHOICE) {
        choice();
        return;
    }
    /* HOME, NEWCHECK, LOAD는 full_menu()가 그린다. */
    const char *line[LEVELS+3];     /* 빈 문자열은 한 줄 띄움 */
    const char *right[LEVELS+3] = {0};
    int level[LEVELS+3] = {0};
    char text[LEVELS+1][160], times[LEVELS][32];
    int n = 0;
    switch (app.screen) {
    case ENDING: {
        long long total = 0;
        line[n++] = "ALL STAGES CLEAR";
        for (int i = 0; i < LEVELS; i++) {
            snprintf(text[i],sizeof text[i],"%02d",i+1);
            snprintf(times[i],sizeof times[i],"REWINDS %d",app.save.rewinds[i]);
            right[n] = times[i];
            level[n] = i+1;
            line[n++] = text[i];
            total += app.save.rewinds[i];
        }
        snprintf(text[LEVELS],sizeof text[LEVELS],"TOTAL REWINDS %lld / ENTER EXIT",total);
        line[n++] = "";
        line[n++] = text[LEVELS];
        break;
    }
    case NOTICE:
        /* 저장 안내는 긴 경우에도 패널 폭을 넘지 않게 두 줄로 나눈다. */
        snprintf(text[0],sizeof text[0],"%.56s",app.notice);
        line[n++] = text[0];
        if (strlen(app.notice) > 56) line[n++] = app.notice+56;
        line[n++] = "";
        line[n++] = "ENTER CONTINUE";
        break;
    case QUIT:
        line[n++] = "QUIT? (Y/N)";
        break;
    case BAD:
        line[n++] = "SAVE FILE CORRUPTED - START NEW GAME? (Y/N)";
        break;
    default: break;
    }
    panel(line,right,level,n);
}

/* 스테이지 한 줄: 번호, 난이도 별, 상태, 되돌리기 횟수를 정해진 열에 쓴다. */
static void stage_row(int i, double y, int replay)
{
    const char *status = i < app.save.finished ? "CLEAR" :
        i == app.save.finished && !replay ? "READY" : "LOCKED";
    if (!replay && app.exists && i+1 == app.save.stage) status = "PLAYING";
    unsigned color = strcmp(status,"PLAYING") ? INK : MINT;
    char num[16], times[32];
    snprintf(num,sizeof num,"[%d]",i+1);
    snprintf(times,sizeof times,"REWINDS %d",app.save.rewinds[i]);
    gfx_text(340,y,22,color,num,0);
    stars(422,y-8,12,i+1,color,BG);
    gfx_text(600,y,22,color,status,0);
    gfx_text(780,y,22,color,times,0);
}

/* 시작 메뉴, 새 게임 확인, 스테이지 선택, 리플레이 목록은 맵 없이 창 전체를 쓴다. */
static void full_menu(void)
{
    const char *item[4];
    int n = 0, stages = app.screen == LOAD, replay = app.back == REPLAY;
    int quit = app_quit_on_home();

    rect(0,0,SCENE_W,SCENE_H,BG);
    if (quit) {
        full_line(404,64,INK,"QUIT? (Y/N)",1);    /* 종료 확인은 질문만 */
        return;
    }
    rect(60,60,SCENE_W-120,3,MINT);
    rect(60,SCENE_H-63,SCENE_W-120,1,LINE);
    full_line(150,56,INK,"ECHO LOOP",1);
    if (stages) {
        for (int i = 0; i < LEVELS; i++)
            stage_row(i,430 - 56*(LEVELS-1)/2 + i*56,replay);
    } else if (app.screen == NEWCHECK) {
        full_line(430,30,INK,"REPLACE SAVED GAME? (Y/N)",0);    /* 목록 자리에 질문 */
    } else {
        item[n++] = "[1]  NEW GAME";
        if (app.exists) {
            item[n++] = "[2]  CONTINUE";
            item[n++] = "[3]  LOAD";
            if (app.save.finished) item[n++] = "[4]  REPLAY";
        }
        /* 목록은 왼쪽을 맞춘 한 덩어리로 가운데에 둔다. */
        double width = 0;
        for (int i = 0; i < n; i++)
            if (gfx_text_width(30,item[i]) > width) width = gfx_text_width(30,item[i]);
        double y = 430 - 64 * (n - 1) / 2;
        for (int i = 0; i < n; i++)
            gfx_text((SCENE_W - width) / 2, y + i * 64, 30, INK, item[i], 0);
    }
}

static Point logo_point(double x, double y, double z)
{
    return (Point){640 + (x-y)*65,105 + (x+y)*32.5-z*65};
}

static void logo_block(double x, double y, double w, double h,
                       double bottom, double top, unsigned color)
{
    quad(logo_point(x,y+h,top),logo_point(x+w,y+h,top),
         logo_point(x+w,y+h,bottom),logo_point(x,y+h,bottom),shade(color,68));
    quad(logo_point(x+w,y,top),logo_point(x+w,y+h,top),
         logo_point(x+w,y+h,bottom),logo_point(x+w,y,bottom),shade(color,48));
    quad(logo_point(x,y,top),logo_point(x+w,y,top),
         logo_point(x+w,y+h,top),logo_point(x,y+h,top),color);
}

/* 2번 로고의 미로와 세 블록을 개별 도형으로 그려 경로를 따라 이동시킨다. */
static void moving_logo(int elapsed)
{
    static const Pos path[] = {
        {0,0},{1,0},{2,0},{3,0},{3,1},{3,2},
        {3,3},{2,3},{1,3},{0,3},{0,2},{0,1}
    };
    static const unsigned colors[] = {0xf1f5f6,0x59d8d0,0xd894ed};
    Point pos[3];
    double phase[3];
    for (int i = 0; i < 3; i++) {
        double advance = (elapsed-250-i*230)/250.0;
        if (advance < 0) advance = 0;
        if (advance > 9-i*3) advance = 9-i*3;
        int from = (int)advance;
        phase[i] = advance-from;
        Pos a = path[from], b = path[(from+1)%12];
        pos[i] = (Point){a.x + (b.x-a.x)*phase[i],a.y + (b.y-a.y)*phase[i]};
    }
    logo_block(0,0,4,4,-0.28,-0.02,0x2c8271);
    for (int depth = 0; depth <= 6; depth++) {
        for (int y = 0; y < 4; y++) {
            int x = depth-y;
            if (x < 0 || x >= 4) continue;
            if (x == 0 || y == 0 || x == 3 || y == 3) {
                double rise = (elapsed-(x+y)*45)/350.0;
                if (rise < 0) rise = 0;
                if (rise > 1) rise = 1;
                logo_block(x+0.02,y+0.02,0.96,0.96,-0.02,0.02+rise*0.03,0xd4e4e9);
            } else {
                logo_block(x+0.02,y+0.02,0.96,0.96,0,0.60,0x65cfa9);
            }
            for (int i = 2; i >= 0; i--) {
                int cell_x = (int)(pos[i].x+0.5), cell_y = (int)(pos[i].y+0.5);
                if (cell_x != x || cell_y != y) continue;
                double lift = phase[i] < 0.5 ? phase[i] : 1-phase[i];
                logo_block(pos[i].x+0.20,pos[i].y+0.20,0.60,0.60,
                           0.05+lift*0.12,0.85+lift*0.12,colors[i]);
            }
        }
    }
}

static void splash(void)
{
    int elapsed = app.splash_elapsed;
    int percent = elapsed >= APP_SPLASH_MS ? 100 : elapsed * 100 / APP_SPLASH_MS;
    rect(0,0,SCENE_W,SCENE_H,0x030319);
    /* 원본의 글자는 유지하고, 위쪽 미로는 움직이는 도형으로 대체한다. */
    gfx_logo(200,36,880,496,1);
    rect(200,36,880,355,0x030319);
    moving_logo(elapsed < APP_SPLASH_MS ? elapsed : APP_SPLASH_MS);
    /* 칸마다 차는 게이지와 그 위를 이동하는 작은 플레이어 블록 */
    for (int i = 0; i < 20; i++)
        rect(440+i*20,572,16,12,i < percent/5 ? MINT : LINE);
    rect(440 + 390*percent/100.0,552,10,12,INK);
    char text[40];
    snprintf(text,sizeof text,"%s %d%%",percent == 100 ? "READY" : "STARTING",percent);
    full_line(628,20,percent == 100 ? MINT : INK,text,0);
}

void scene_paint(void)
{
    if (app.screen == SPLASH) {
        splash();
        return;
    }
    if (app.screen == HOME || app.screen == NEWCHECK || app.screen == LOAD ||
        app_quit_on_home()) {
        full_menu();
        if (!app.storage_ok)
            full_line(746,13,0xff9e86,"SAVE WRITE FAILED - PLAYING WITHOUT AUTOSAVE",0);
        return;
    }
    rect(0,0,SCENE_W,SCENE_H,BG);
    Game preview = {0};
    const Game *g = &app.g;
    /* 스테이지 선택창 뒤에는 고른 스테이지의 처음 모습을 보여 준다. */
    int picked = app.screen == CHOICE && app.pick >= 1 && app.pick <= LEVELS &&
                 app.maps[app.pick-1].w > 0;
    if (picked) {
        preview.m = &app.maps[app.pick-1];
        reset_loop(&preview,0);
        g = &preview;
    } else if (!g->m) {
        preview.m = &app.maps[0];
        preview.actor[0] = preview.m->start;
        g = &preview;
    }
    if (!g->m || g->m->w < 1 || g->m->w > 60 || g->m->h < 1 || g->m->h > 18) g = NULL;
    if (g) board(g);
    hud(g);
    menu();
    if (!app.storage_ok)
        full_line(746,13,0xff9e86,"SAVE WRITE FAILED - PLAYING WITHOUT AUTOSAVE",0);
}
