#include "app.h"
#include "map.h"
#include "scene.h"
#include "sim.h"

#include <assert.h>
#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static FILE *svg;
static int texts, polygons;
static int logos;
static double splash_actor_x[3], splash_actor_y[3];
static unsigned colors[20000];
static char labels[128][180];
static double text_boxes[128][4], baselines[128];

static void point(double x, double y)
{
    assert(isfinite(x) && isfinite(y));
    assert(x >= 0 && x <= SCENE_W && y >= 0 && y <= SCENE_H);
}

void gfx_polygon(const double *xy, int n, unsigned color)
{
    assert(n >= 3 && polygons < 20000);
    colors[polygons++] = color;
    const unsigned actor_colors[] = {0xf1f5f6, 0x59d8d0, 0xd894ed};
    for (int i = 0; i < 3; i++) {
        if (color == actor_colors[i]) {
            splash_actor_x[i] = xy[0];
            splash_actor_y[i] = xy[1];
        }
    }
    if (svg) fprintf(svg, "<polygon fill='#%06x' points='", color);
    for (int i = 0; i < n; i++) {
        point(xy[2*i], xy[2*i+1]);
        if (svg) fprintf(svg, "%g,%g ", xy[2*i], xy[2*i+1]);
    }
    if (svg) fputs("'/>\n", svg);
}

void gfx_oval(double x, double y, double w, double h, unsigned color)
{
    assert(w >= 0 && h >= 0);
    point(x, y);
    point(x+w, y+h);
    if (svg) fprintf(svg, "<ellipse cx='%g' cy='%g' rx='%g' ry='%g' fill='#%06x'/>\n",
                     x+w/2, y+h/2, w/2, h/2, color);
}

void gfx_logo(double x, double y, double w, double h, double opacity)
{
    point(x,y);
    point(x+w,y+h);
    assert(opacity >= 0 && opacity <= 1);
    logos++;
    if (svg)
        fprintf(svg,"<image href='../../assets/echo-loop-logo.png' x='%g' y='%g' width='%g' height='%g' opacity='%g'/>\n",
                x,y,w,h,opacity);
}

static void escaped(const char *s)
{
    for (; *s; s++) {
        if (*s == '&') fputs("&amp;", svg);
        else if (*s == '<') fputs("&lt;", svg);
        else if (*s == '>') fputs("&gt;", svg);
        else fputc(*s, svg);
    }
}

void gfx_text(double x, double y, double size, unsigned color, const char *s, int bold)
{
    assert(texts < 128 && size > 0);
    point(x, y-size);
    point(x + strlen(s)*size*0.7, y+size*0.25);
    assert(strstr(s, "·") == NULL);
    double right = x + strlen(s)*size*0.7;
    for (int i = 0; i < texts; i++) {
        const double *b = text_boxes[i];
        assert(right <= b[0] || x >= b[2] || y+size*0.25 <= b[1] || y-size >= b[3]);
    }
    text_boxes[texts][0] = x;
    text_boxes[texts][1] = y-size;
    text_boxes[texts][2] = right;
    text_boxes[texts][3] = y+size*0.25;
    baselines[texts] = y;
    snprintf(labels[texts++], sizeof labels[0], "%s", s);
    if (svg) {
        fprintf(svg, "<text x='%g' y='%g' font-size='%g' fill='#%06x' font-family='monospace' font-weight='%s'>",
                x, y, size, color, bold ? "bold" : "normal");
        escaped(s);
        fputs("</text>\n", svg);
    }
}

static int has(const char *s)
{
    for (int i = 0; i < texts; i++)
        if (strstr(labels[i], s)) return 1;
    return 0;
}

/* s가 들어 있는 문구 중 화면 가운데에 놓인 것이 있는지 */
static int centered(const char *s)
{
    for (int i = 0; i < texts; i++) {
        const double *b = text_boxes[i];
        double left = b[0], size = (b[3] - b[1]) / 1.25;
        double middle = left + strlen(labels[i]) * size * 0.6 / 2;
        if (strstr(labels[i], s) && fabs(middle - SCENE_W / 2.0) < 1)
            return 1;
    }
    return 0;
}

/* 안내창(y 142~508) 안 문구 묶음이 창의 위아래 가운데에 있는지 */
static int middled(void)
{
    double top = SCENE_H, bottom = 0;
    for (int i = 0; i < texts; i++) {
        const double *b = text_boxes[i];
        if (b[1] < 142 || b[3] > 508) continue;
        if (b[1] < top) top = b[1];
        if (b[3] > bottom) bottom = b[3];
    }
    return bottom > top && fabs((top + bottom) / 2 - 325) < 8;
}

/* s가 들어 있는 문구의 오른쪽 끝 */
static double right_end(const char *s)
{
    for (int i = 0; i < texts; i++)
        if (strstr(labels[i], s))
            return text_boxes[i][0] + strlen(labels[i]) * (text_boxes[i][3] - text_boxes[i][1]) / 1.25 * 0.6;
    return -1;
}

/* 최하단 상태 안내 줄(y 714)에 글자가 있는지 */
static int bottom_bar(void)
{
    for (int i = 0; i < texts; i++)
        if (baselines[i] > 700 && baselines[i] < 730) return 1;
    return 0;
}

static int count(unsigned color)
{
    int n = 0;
    for (int i = 0; i < polygons; i++) n += colors[i] == color;
    return n;
}

static void paint(const char *name)
{
    texts = polygons = logos = 0;
    if (name) {
        char path[128];
        snprintf(path, sizeof path, "tests/bin/scene-%s.svg", name);
        svg = fopen(path, "w");
        assert(svg);
        fputs("<svg xmlns='http://www.w3.org/2000/svg' width='1280' height='760' viewBox='0 0 1280 760'>\n", svg);
    }
    App before;
    memcpy(&before, &app, sizeof before);
    scene_paint();
    assert(memcmp(&before, &app, sizeof app) == 0);
    assert(texts > 0);
    if (svg) {
        fputs("</svg>\n", svg);
        assert(!ferror(svg) && fclose(svg) == 0);
        svg = NULL;
    }
}

int main(void)
{
    app.screen = SPLASH;
    const int phases[] = {0, 400, 1600, APP_SPLASH_MS, APP_SPLASH_MS + APP_SPLASH_READY_MS};
    for (unsigned i = 0; i < sizeof phases / sizeof phases[0]; i++) {
        app.splash_elapsed = phases[i];
        paint(i == 2 ? "splash" : NULL);
        assert(logos >= 1 && logos <= 2 && !has("SKIP") && !has("NEW GAME") && !has("GATES"));
        if (phases[i] >= APP_SPLASH_MS)
            assert(has("READY 100%"));
        else
            assert(has("STARTING"));
    }
    /* 게이지가 아니라 로고 내부의 세 캐릭터 좌표가 실제로 바뀌어야 한다. */
    app.splash_elapsed = 700;
    paint("splash-early");
    double old_x[3], old_y[3];
    memcpy(old_x,splash_actor_x,sizeof old_x);
    memcpy(old_y,splash_actor_y,sizeof old_y);
    app.splash_elapsed = 1700;
    paint("splash-moving");
    for (int i = 0; i < 3; i++) {
        assert(count((unsigned[]){0xf1f5f6,0x59d8d0,0xd894ed}[i]) == 1);
        assert(fabs(old_x[i]-splash_actor_x[i]) + fabs(old_y[i]-splash_actor_y[i]) > 20);
    }
    app.storage_ok = 1;
    app.exists = 1;
    app.save.finished = 2;
    for (int i = 0; i < LEVELS; i++) assert(read_map(&app.maps[i], i+1));
    for (int i = 0; i < LEVELS; i++) {
        app.g = (Game){.m = &app.maps[i]};
        reset_loop(&app.g, app.maps[i].max-1);
        for (int r = 0; r < app.g.round; r++) {
            app.g.actor[r] = app.g.m->plate[r % app.g.m->np];
            app.g.charge[r % app.g.m->np] = 1;
        }
        app.g.open[0] = 1;
        app.g.tick = 20;
        app.screen = PLAY;
        char name[20];
        snprintf(name, sizeof name, "stage%d", i+1);
        paint(name);
        /* Echo 목록은 이 스테이지에 나올 수 있는 Echo 수만큼 */
        char echo[20];
        snprintf(echo, sizeof echo, "ECHO %d", app.maps[i].max-1);
        assert(has(echo));
        snprintf(echo, sizeof echo, "ECHO %d", app.maps[i].max);
        assert(!has(echo));
    }
    app.g.m = &app.maps[3];
    reset_loop(&app.g, 2);
    app.g.actor[0] = app.g.m->plate[0];
    app.g.actor[1] = app.g.m->plate[1];
    app.g.open[1] = 1;
    paint("three-gates");
    assert(has("A CLOSED") && has("B OPEN") && has("C CLOSED") && !has("BOX"));
    assert(has("[WASD] MOVE") && has("[ENTER] START") && has("[P] REWIND") &&
           has("[O] END LOOP") && has("[ESC] STAGES"));
    /* 상단: 왼쪽 STAGE 번호, 가운데 초:1/100초 형태의 시간, 오른쪽 회차와 되돌리기 */
    assert(has("STAGE 4") && !has("ECHO LOOP") && !has("TIME-LOOP") && !has("Junction"));
    assert(centered("20:00") && !has("TIME "));
    assert(has("REWIND 0     LOOP 3/4") && fabs(right_end("LOOP 3/4") - 1232) < 1);
    assert(has("ELEMENTS") && !has("LEGEND") && has("ECHO 3") && !has("ECHO 4"));
    assert(!bottom_bar());
    assert(count(0xe49a88) == 2);
    assert(count(0x59d8d0) == 1 && count(0xd894ed) == 1 && count(0xf1f5f6) == 1);
    app.g.actor[0] = app.g.actor[1] = app.g.actor[2];
    paint(NULL);
    assert(count(0x59d8d0) == 0 && count(0xd894ed) == 0 && count(0xf1f5f6) == 1);
    app.g.actor[2] = app.g.m->plate[2];
    paint(NULL);
    assert(count(0x59d8d0) == 0 && count(0xd894ed) == 1);
    for (int screen = HOME; screen <= NOTICE; screen++) {
        app.screen = (enum Screen)screen;
        snprintf(app.notice, sizeof app.notice, "MAP CHANGED - stage restarts at loop 1.");
        if (screen == FAIL) app.g.tick = app.g.m->limit;
        else app.g.tick = 0;
        paint(screen == FAIL ? "fail" : screen == LOAD ? "load" : NULL);
        if (screen == FAIL) {
            assert(has("TIME OVER") && has("SELECT LOOP 1-3"));
            assert(has("PRESS A NUMBER TO RESTART"));
        }
    }
    /* 시작 메뉴와 스테이지 선택은 맵과 정보 패널 없이 창 전체를 쓴다. */
    app.screen = HOME;
    app.exists = 1;
    app.save.finished = 1;
    paint("home");
    assert(has("[4]  REPLAY") && !has("PLATES") && !has("LEGEND"));
    app.screen = LOAD;
    app.back = HOME;
    app.save.stage = 2;
    paint("stages");
    assert(has("STAGE SELECT") && has("PLAYING") && !has("GATES"));
    /* 안내창의 문구는 화면 가운데에 맞춘다. */
    app.screen = READY;
    paint("ready");
    assert(centered("[ENTER] START") && centered("[WASD] MOVE"));
    assert(!has("20:00") && !has("ENTER START / ESC STAGES"));
    assert(count(0x0d1d2a) == 0 && count(0xf1f5f6) == 1);
    assert(has("PLATES") && has("GATES") && has("ELEMENTS"));
    app_input('\n');
    assert(app.screen == PLAY && app.g.tick == 0);
    paint(NULL);
    assert(centered("20:00") && count(0x0d1d2a) == 0);
    app.screen = REWIND;
    paint("rewind");
    assert(centered("REWIND") && centered("SELECT LOOP") && centered("ESC CANCEL") && middled());
    app.screen = ENDING;
    paint("ending");
    assert(centered("ALL STAGES CLEAR") && centered("ENTER EXIT") && middled());
    /* 최하단 상태 안내 줄은 없고, 조작 안내는 게임 화면에서만 보여 준다. */
    static const enum Screen others[] = {CHOICE, CLEAR, ENDING, NOTICE, QUIT, NEWCHECK, BAD};
    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) {
        app.screen = others[i];
        paint(NULL);
        assert(!bottom_bar() && !has("[WASD]"));
    }
    /* 3번 맵: 상자가 있는 맵에서는 상자를 그리고 범례와 조작 안내에 넣는다. */
    {
        Game keep = app.g;
        enum Screen screen = app.screen;
        app.screen = PLAY;
        app.g = (Game){.m = &app.maps[2]};
        reset_loop(&app.g, 1);
        paint("box");
        assert(count(0xb98a4e) == 2 && has("BOX") && has("[K] BOX"));   /* 상자, 범례 */
        app.g.actor[1] = app.g.box[0];
        app.g.held[0] = 2;
        paint(NULL);
        assert(count(0xb98a4e) == 2);   /* 든 상자는 머리 위에 하나, 범례 */
        app.g = keep;
        app.screen = screen;
    }
    /* 4번 맵: 다음 회차의 시작 칸을 표시한다. 그 뒤 회차는 보여 주지 않는다. */
    {
        Game keep = app.g;
        enum Screen screen = app.screen;
        app.screen = PLAY;
        app.g = (Game){.m = &app.maps[3]};
        reset_loop(&app.g, 0);
        paint("next");
        assert(count(0xffd166) == 2 && has("NEXT 2") && has("NEXT START") && !has("NEXT 3"));
        reset_loop(&app.g, 1);
        paint(NULL);
        assert(has("NEXT 3") && !has("NEXT 2"));
        /* 회차를 시작하고 5초(50틱) 동안만 보여 준다. */
        app.g.tick = 49;
        paint(NULL);
        assert(count(0xffd166) == 2 && has("NEXT 3"));
        app.g.tick = 50;
        paint(NULL);
        assert(count(0xffd166) == 0 && !has("NEXT"));
        /* 마지막 회차와 리플레이에는 없다. */
        reset_loop(&app.g, app.maps[3].max - 1);
        paint(NULL);
        assert(count(0xffd166) == 0 && !has("NEXT"));
        reset_loop(&app.g, 0);
        app.screen = REPLAY;
        paint(NULL);
        assert(count(0xffd166) == 0 && !has("NEXT"));
        /* 대기 화면의 안내창과 겹치지 않는다. */
        app.screen = READY;
        paint(NULL);
        assert(!has("NEXT 2"));
        app.g = keep;
        app.screen = screen;
    }
    Map large = {.name = "Maximum map", .id = 5, .w = 60, .h = 18, .limit = 250, .max = 5, .np = 6};
    for (int y = 0; y < 18; y++)
        for (int x = 0; x < 60; x++)
            large.tile[y][x] = (!x || !y || x == 59 || y == 17) ? '#' : '.';
    for (int i = 0; i < PLATES; i++) {
        large.required[i] = 1;
        large.gate[i] = i;
        large.tile[2][i+2] = (char)('a'+i);
        large.tile[4][i+2] = (char)('A'+i);
    }
    large.tile[16][58] = '!';
    app.g = (Game){.m = &large, .round = 4};
    app.screen = PLAY;
    paint("maximum");
    for (int i = 0; i < PLATES; i++) {
        char gate[20];
        snprintf(gate, sizeof gate, "%c CLOSED", 'A'+i);
        assert(has(gate));
    }
    app.storage_ok = 0;
    paint(NULL);
    assert(has("SAVE WRITE FAILED"));
    memset(large.name, 'M', sizeof large.name-1);
    memset(app.notice, 'N', sizeof app.notice-1);
    app.save.current = INT_MAX;
    for (int i = 0; i < LEVELS; i++) {
        app.save.rewinds[i] = INT_MAX;
        memset(app.maps[i].name, 'M', sizeof app.maps[i].name-1);
    }
    for (int screen = HOME; screen <= NOTICE; screen++) {
        app.screen = (enum Screen)screen;
        paint(NULL);
    }
    app.screen = LOAD;
    app.back = REPLAY;
    paint(NULL);
    assert(has("REPLAY ARCHIVE"));
    memset(&app, 0, sizeof app);
    paint(NULL);
    assert(has("NEW GAME") && !has("CONTINUE") && !has("[4]"));
    puts("PASS: scene bounds, gates, actors, overlap priority and all screens");
    return 0;
}
