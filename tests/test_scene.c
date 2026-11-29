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
static unsigned colors[20000];
static char labels[128][180];
static double text_boxes[128][4];

static void point(double x, double y)
{
    assert(isfinite(x) && isfinite(y));
    assert(x >= 0 && x <= SCENE_W && y >= 0 && y <= SCENE_H);
}

void gfx_polygon(const double *xy, int n, unsigned color)
{
    assert(n >= 3 && polygons < 20000);
    colors[polygons++] = color;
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

static int count(unsigned color)
{
    int n = 0;
    for (int i = 0; i < polygons; i++) n += colors[i] == color;
    return n;
}

static void paint(const char *name)
{
    texts = polygons = 0;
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
    }
    app.g.m = &app.maps[3];
    reset_loop(&app.g, 2);
    app.g.actor[0] = app.g.m->plate[0];
    app.g.actor[1] = app.g.m->plate[1];
    app.g.open[1] = 1;
    paint("three-gates");
    assert(has("A CLOSED") && has("B OPEN") && has("C CLOSED"));
    assert(has("REWIND P") && !has("REWIND T"));
    assert(has("END LOOP O"));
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
    assert(centered("ENTER START / ESC STAGES") && centered("MOVE WASD   START") && middled());
    app.screen = REWIND;
    paint("rewind");
    assert(centered("REWIND") && centered("SELECT LOOP") && centered("ESC CANCEL") && middled());
    app.screen = ENDING;
    paint("ending");
    assert(centered("ALL STAGES CLEAR") && centered("ENTER EXIT") && middled());
    /* 맨 아래 안내는 화면마다 실제로 누를 키를 알려 준다. */
    static const struct { enum Screen screen; const char *hint; } footer[] = {
        {CHOICE, "USE A NUMBER TO CHOOSE / ESC BACK"},
        {CLEAR, "ENTER NEXT STAGE / ESC QUIT"},
        {ENDING, "ENTER EXIT"},
        {NOTICE, "ENTER CONTINUE / ESC QUIT"},
        {QUIT, "Y QUIT / N CANCEL"},
        {NEWCHECK, "Y NEW GAME / N CANCEL"},
        {BAD, "Y NEW GAME / N QUIT"},
    };
    for (size_t i = 0; i < sizeof footer / sizeof footer[0]; i++) {
        app.screen = footer[i].screen;
        paint(NULL);
        assert(centered(footer[i].hint) && !has("MOVE WASD"));
        assert(footer[i].screen == CHOICE || !has("USE A NUMBER"));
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
