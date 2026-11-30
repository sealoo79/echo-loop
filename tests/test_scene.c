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
static int group_active, echo_groups;
static unsigned group_color;
static double echo_opacity[4];
static double gate_top[8], gate_posts[2][8];
static int gate_post_count;
static double splash_actor_x[3], splash_actor_y[3];
static double panel_box[4];     /* 안내창 바탕의 왼쪽, 위, 오른쪽, 아래 */
static double veil_opacity;     /* 마지막으로 그린 반투명 바탕의 불투명도 */
static double wall_box[4];      /* 맵 벽이 차지한 왼쪽, 위, 오른쪽, 아래 */
static int walls_on_list;       /* ELEMENTS 자리에 겹친 벽 꼭짓점 수 */
static unsigned star_colors[64];    /* 꼭짓점 10개인 도형(별)의 색 */
static double star_y[64];
static int star_shapes;
static int footer_lines;        /* 조작 안내 위의 가로선 */
static unsigned colors[20000], text_colors[128];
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
    if (group_active) {
        assert(color != 0xf1f5f6);      /* 현재 플레이어는 반투명 그룹 밖 */
        for (int i = 0; i < 4; i++)
            if (color == (unsigned[]){0x59d8d0,0xd894ed,0x699af5,0xf17b83}[i])
                group_color = color;
    }
    footer_lines += n == 4 && xy[0] == 40 && xy[1] == 660;
    const unsigned actor_colors[] = {0xf1f5f6, 0x59d8d0, 0xd894ed};
    for (int i = 0; i < 3; i++) {
        if (color == actor_colors[i]) {
            splash_actor_x[i] = xy[0];
            splash_actor_y[i] = xy[1];
        }
    }
    if (color == 0xe49a88) memcpy(gate_top,xy,sizeof gate_top);
    if (color == 0x76f5d6 && n == 4 && xy[3] > xy[1] && gate_post_count < 2)
        memcpy(gate_posts[gate_post_count++],xy,sizeof gate_posts[0]);
    if (n == 10) {
        assert(star_shapes < 64);
        star_y[star_shapes] = xy[1];
        star_colors[star_shapes++] = color;
    }
    if (n == 4 && color == 0x0d1d2a) {
        panel_box[0] = xy[0];
        panel_box[1] = xy[1];
        panel_box[2] = xy[4];
        panel_box[3] = xy[5];
    }
    for (int i = 0; color == 0x587487 && i < n; i++) {
        double x = xy[2*i], y = xy[2*i+1];
        if (x < wall_box[0]) wall_box[0] = x;
        if (y < wall_box[1]) wall_box[1] = y;
        if (x > wall_box[2]) wall_box[2] = x;
        if (y > wall_box[3]) wall_box[3] = y;
        walls_on_list += x < 170 && y > 110 && y < 305;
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

void gfx_begin_group(void)
{
    assert(!group_active);
    group_active = 1;
    group_color = 0;
    if (svg) fputs("<g opacity='0.60'>\n",svg);
}

void gfx_end_group(double opacity)
{
    assert(group_active && fabs(opacity-0.60) < 0.0001);
    assert(group_color);
    for (int i = 0; i < 4; i++)
        if (group_color == (unsigned[]){0x59d8d0,0xd894ed,0x699af5,0xf17b83}[i])
            echo_opacity[i] = opacity;
    echo_groups++;
    group_active = 0;
    if (svg) fputs("</g>\n",svg);
}

void gfx_veil(double x, double y, double w, double h, unsigned color, double opacity)
{
    assert(w >= 0 && h >= 0 && opacity > 0 && opacity < 1 && polygons < 20000);
    point(x, y);
    point(x+w, y+h);
    colors[polygons++] = color;
    veil_opacity = opacity;
    panel_box[0] = x;
    panel_box[1] = y;
    panel_box[2] = x+w;
    panel_box[3] = y+h;
    if (svg) fprintf(svg, "<rect x='%g' y='%g' width='%g' height='%g' fill='#%06x' fill-opacity='%g'/>\n",
                     x, y, w, h, color, opacity);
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

/* 창의 글꼴 대신 쓰는 글자 폭. 실제 굵은 글꼴보다 좁지 않게 잡는다. */
static double glyph_width = 0.7;

double gfx_text_width(double size, const char *s)
{
    return (double)strlen(s) * size * glyph_width;
}

void gfx_text(double x, double y, double size, unsigned color, const char *s, int bold)
{
    assert(texts < 128 && size > 0);
    point(x, y-size);
    point(x + gfx_text_width(size, s), y+size*0.25);
    assert(strstr(s, "·") == NULL);
    double right = x + gfx_text_width(size, s);
    for (int i = 0; i < texts; i++) {
        const double *b = text_boxes[i];
        assert(right <= b[0] || x >= b[2] || y+size*0.25 <= b[1] || y-size >= b[3]);
    }
    text_boxes[texts][0] = x;
    text_boxes[texts][1] = y-size;
    text_boxes[texts][2] = right;
    text_boxes[texts][3] = y+size*0.25;
    baselines[texts] = y;
    text_colors[texts] = color;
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
        double middle = left + gfx_text_width(size, labels[i]) / 2;
        if (strstr(labels[i], s) && fabs(middle - SCENE_W / 2.0) < 1)
            return 1;
    }
    return 0;
}

/* 안내창(y 197~563) 안 문구 묶음이 창의 위아래 가운데에 있는지 */
static int middled(void)
{
    double top = SCENE_H, bottom = 0;
    for (int i = 0; i < texts; i++) {
        const double *b = text_boxes[i];
        if (b[1] < 197 || b[3] > 563 || b[0] < 280) continue;
        if (b[1] < top) top = b[1];
        if (b[3] > bottom) bottom = b[3];
    }
    return bottom > top && fabs((top + bottom) / 2 - SCENE_H / 2.0) < 8;
}

/* s가 들어 있는 문구의 오른쪽 끝 */
static double right_end(const char *s)
{
    for (int i = 0; i < texts; i++)
        if (strstr(labels[i], s))
            return text_boxes[i][2];
    return -1;
}

/* 최하단 상태 안내 줄(y 714)에 글자가 있는지 */
static int bottom_bar(void)
{
    for (int i = 0; i < texts; i++)
        if (baselines[i] > 700 && baselines[i] < 730) return 1;
    return 0;
}

/* 문구가 정확히 s인 글자의 색, 없으면 0 */
static unsigned color_of(const char *s)
{
    for (int i = 0; i < texts; i++)
        if (!strcmp(labels[i], s)) return text_colors[i];
    return 0;
}

/* 문구가 s로 시작하는 글자들의 왼쪽 위치가 모두 같으면 그 개수, 아니면 0 */
static int column(const char *s)
{
    double x = -1;
    int n = 0;
    for (int i = 0; i < texts; i++) {
        if (strncmp(labels[i], s, strlen(s))) continue;
        if (n && fabs(text_boxes[i][0] - x) > 0.5) return 0;
        x = text_boxes[i][0];
        n++;
    }
    return n;
}

/* ELEMENTS는 맵 영역 왼쪽 위에 한 줄씩 세로로 있고, 하단에는 없다. */
static int elements_column(void)
{
    static const char *names[] = {"PLAYER", "ECHO ", "EXIT FLAG", "BOX", "NEXT START"};
    double title = -1, x = -1, last = 0;
    int rows = 0;
    for (int i = 0; i < texts; i++) {
        if (!strcmp(labels[i], "ELEMENTS")) {
            title = baselines[i];
            if (text_boxes[i][0] > 60 || title < 100 || title > 160) return 0;
            continue;
        }
        for (unsigned n = 0; n < sizeof names / sizeof names[0]; n++) {
            if (strncmp(labels[i], names[n], strlen(names[n]))) continue;
            if (rows && fabs(text_boxes[i][0] - x) > 0.5) return 0;     /* 같은 열 */
            if (baselines[i] <= last || baselines[i] > 360) return 0;   /* 아래로 차례대로 */
            x = text_boxes[i][0];
            last = baselines[i];
            rows++;
        }
    }
    return title > 0 && x < 100 && rows >= 3;
}

/* 문구가 정확히 s인 글자 가운데 가장 큰 것의 번호, 없으면 -1 */
static int biggest(const char *s)
{
    int found = -1;
    for (int i = 0; i < texts; i++)
        if (!strcmp(labels[i], s) && (found < 0 ||
            text_boxes[i][3] - text_boxes[i][1] > text_boxes[found][3] - text_boxes[found][1]))
            found = i;
    return found;
}

static int copies(const char *s)
{
    int n = 0;
    for (int i = 0; i < texts; i++) n += !strcmp(labels[i], s);
    return n;
}

/* 문구가 정확히 s인 글자의 크기와 왼쪽 위치. 없으면 -1 */
static double size_of(const char *s)
{
    int i = biggest(s);
    return i < 0 ? -1 : (text_boxes[i][3] - text_boxes[i][1]) / 1.25;
}

static double left_of(const char *s)
{
    for (int i = 0; i < texts; i++)
        if (!strcmp(labels[i], s)) return text_boxes[i][0];
    return -1;
}

static double top_of(const char *s)
{
    int i = biggest(s);
    return i < 0 ? -1 : text_boxes[i][1];
}

/* 색이 color인 별 모양 수 */
static int star_count(unsigned color)
{
    int n = 0;
    for (int i = 0; i < star_shapes; i++) n += star_colors[i] == color;
    return n;
}

static int count(unsigned color)
{
    int n = 0;
    for (int i = 0; i < polygons; i++) n += colors[i] == color;
    return n;
}

static void paint(const char *name)
{
    assert(!group_active);
    echo_groups = 0;
    memset(echo_opacity,0,sizeof echo_opacity);
    footer_lines = 0;
    texts = polygons = logos = walls_on_list = star_shapes = 0;
    wall_box[0] = SCENE_W;
    wall_box[1] = SCENE_H;
    wall_box[2] = wall_box[3] = 0;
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
    assert(!group_active);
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
        assert(logos == 1 && !has("SKIP") && !has("NEW GAME") && !has("GATES"));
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
    /* READY 동안에도 원본 사진으로 바뀌지 않고 마지막 블록 위치를 유지한다. */
    app.splash_elapsed = APP_SPLASH_MS;
    paint("splash-final");
    memcpy(old_x,splash_actor_x,sizeof old_x);
    memcpy(old_y,splash_actor_y,sizeof old_y);
    app.splash_elapsed = APP_SPLASH_MS + APP_SPLASH_READY_MS - 1;
    paint("splash-ready");
    for (int i = 0; i < 3; i++) {
        assert(count((unsigned[]){0xf1f5f6,0x59d8d0,0xd894ed}[i]) == 1);
        assert(old_x[i] == splash_actor_x[i] && old_y[i] == splash_actor_y[i]);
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
        /* 맵은 하단 여백까지 크게 그리고, 왼쪽 위 목록과 아래 조작 안내는 가리지 않는다. */
        assert(wall_box[2] - wall_box[0] >= 1050 && wall_box[3] - wall_box[1] >= 330);
        assert(wall_box[1] > 105 && wall_box[3] < 655 && walls_on_list == 0);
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
    /* 하단의 발판·문 목록은 없다. */
    assert(!has("PLATES") && !has("GATES") && !has("CLOSED") && !has("OPEN") && !has("BOX"));
    assert(has("[WASD] MOVE") && has("[ENTER] START") && has("[P] REWIND") &&
           has("[O] END LOOP") && has("[ESC] STAGES"));
    /* 상단: 왼쪽 STAGE 번호, 가운데 초:1/100초 형태의 시간, 오른쪽 회차와 되돌리기 */
    assert(has("STAGE 4") && !has("ECHO LOOP") && !has("TIME-LOOP") && !has("Junction"));
    assert(centered("20:00") && !has("TIME "));
    assert(has("REWIND 0        LOOP 3/4") && fabs(right_end("LOOP 3/4") - 1232) < 1);
    assert(has("ELEMENTS") && !has("LEGEND") && has("ECHO 3") && !has("ECHO 4"));
    assert(elements_column());
    assert(!bottom_bar());
    assert(count(0xe49a88) == 2);
    /* Echo 색은 맵의 Echo 하나와 ELEMENTS의 네모 하나 */
    assert(count(0x59d8d0) == 2 && count(0xd894ed) == 2 && count(0xf1f5f6) == 1);
    assert(footer_lines == 1);
    /* 리플레이 재생과 완료 화면에는 조작 안내도 그 위의 선도 없다. */
    app.screen = REPLAY;
    app.pick = 4;
    paint("replay");
    assert(!has("[WASD]") && !has("[ESC]") && !footer_lines);
    assert(has("STAGE 4") && has("ELEMENTS"));
    app.screen = NOTICE;
    snprintf(app.notice, sizeof app.notice, "%s", APP_REPLAY_DONE);
    paint(NULL);
    assert(!footer_lines);
    app.screen = PLAY;
    app.g.actor[0] = app.g.actor[1] = app.g.actor[2];
    paint(NULL);
    assert(count(0x59d8d0) == 1 && count(0xd894ed) == 1 && count(0xf1f5f6) == 1);
    app.g.actor[2] = app.g.m->plate[2];
    paint(NULL);
    assert(count(0x59d8d0) == 1 && count(0xd894ed) == 2);
    app.pick = 1;
    for (int screen = HOME; screen <= NOTICE; screen++) {
        app.screen = (enum Screen)screen;
        snprintf(app.notice, sizeof app.notice, "MAP CHANGED - stage restarts at loop 1.");
        if (screen == FAIL) app.g.tick = app.g.m->limit;
        else app.g.tick = 0;
        paint(screen == FAIL ? "fail" : screen == LOAD ? "load" : NULL);
        /* TIME OVER와 CLEAR는 큰 제목과 Enter 안내만 가운데에 */
        if (screen == FAIL || screen == CLEAR) {
            const char *title = screen == FAIL ? "TIME OVER" : "CLEAR";
            assert(color_of(title) && color_of("Press to [ENTER]"));
            assert(!has("ECHO LOOP") && !has("SELECT LOOP") && !has("STAGE CLEAR"));
            assert(!has("ENTER NEXT STAGE") && !has("PRESS A NUMBER"));
            assert(size_of(title) >= 56 && size_of("Press to [ENTER]") < 30);
            assert(centered(title) && centered("Press to [ENTER]") && middled());
        }
        /* 클리어한 스테이지를 다시 고르면 왼쪽을 맞춘 선택지와 뒤로 */
        if (screen == CHOICE) {
            assert(!has("ECHO LOOP") && !has("PLAY FROM LOOP") && !has("[1] CONTINUE"));
            /* 고른 스테이지 번호를 크게, 그 아래에 선택지와 뒤로 */
            assert(size_of("STAGE 1") >= 56 && centered("STAGE 1"));
            assert(top_of("STAGE 1") < top_of("[1] RESTART"));
            assert(top_of("[1] RESTART") < top_of("[2] REPLAY"));
            assert(top_of("[2] REPLAY") < top_of("[ESC] BACK"));
            /* 뒤 화면도 하던 스테이지(4)가 아니라 고른 스테이지(1)의 처음 모습 */
            assert(copies("STAGE 1") == 2 && !has("STAGE 4"));
            assert(has("LOOP 1/2") && has("15:00") && has("REWIND 0"));
            assert(has("ECHO 1") && !has("ECHO 2") && !has("BOX"));
            assert(!has("NEXT") && count(0xffd166) == 0);
            assert(color_of("[1] RESTART") && color_of("[2] REPLAY") && centered("[ESC] BACK"));
            assert(fabs(left_of("[1] RESTART") - left_of("[2] REPLAY")) < 0.5);
            assert(fabs(left_of("[1] RESTART") + gfx_text_width(size_of("[1] RESTART"), "[1] RESTART")/2
                        - SCENE_W/2.0) < 1);
            assert(middled());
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
    assert(has("ECHO LOOP") && has("PLAYING") && !has("GATES"));
    assert(!has("STAGE SELECT") && !has("Use a number"));
    /* 안내창의 문구는 화면 가운데에 맞춘다. */
    app.screen = READY;
    paint("ready");
    assert(centered("[ENTER] START") && centered("[WASD] MOVE"));
    assert(!has("20:00") && !has("ENTER START / ESC STAGES"));
    assert(count(0x0d1d2a) == 0 && count(0xf1f5f6) == 1);
    assert(!has("PLATES") && !has("GATES") && elements_column());
    app_input('\n');
    assert(app.screen == PLAY && app.g.tick == 0);
    paint(NULL);
    assert(centered("20:00") && count(0x0d1d2a) == 0);
    /* 되돌리기 화면: 시간 자리에 PAUSE, 맵을 가리는 큰 창에 전체 회차만 */
    {
        Game keep = app.g;
        app.g = (Game){.m = &app.maps[3]};
        reset_loop(&app.g, 2);
        app.back = PLAY;
        app.screen = REWIND;
        paint("rewind");
        assert(centered("PAUSE") && !has("20:00"));
        assert(!has("SELECT LOOP") && count(0x0d1d2a) == 1);
        /* 이 화면의 Esc는 취소 */
        assert(centered("[ESC] CANCEL") && !has("[ESC] STAGES"));
        /* 창은 화면 가운데의 알맞은 크기이고, 뒤의 맵이 20% 비친다. */
        double wide = panel_box[2] - panel_box[0], tall = panel_box[3] - panel_box[1];
        assert(wide >= 860 && wide <= 960 && tall >= 220 && tall <= 280);
        assert(panel_box[0] >= 180);      /* 왼쪽 ELEMENTS를 덮지 않는다. */
        assert(fabs((panel_box[1] + panel_box[3])/2 - SCENE_H/2.0) < 1);
        assert(fabs((panel_box[0] + panel_box[2])/2 - SCENE_W/2.0) < 1);
        assert(fabs(veil_opacity - 0.8) < 0.001);
        assert(count(0x587487) > 0);    /* 창 뒤의 벽도 그린다. */
        /* 돌아갈 수 있는 회차(지금 회차까지)는 흰색, 그 뒤는 회색 */
        assert(color_of("[LOOP 1]") == 0xeaf5f6 && color_of("[LOOP 2]") == 0xeaf5f6);
        assert(color_of("[LOOP 3]") == 0xeaf5f6 && color_of("[LOOP 4]") == 0x66737d);
        assert(!has("[LOOP 5]"));
        /* 회차 묶음은 창의 가로세로 가운데 */
        double left = SCENE_W, right = 0, top = SCENE_H, bottom = 0;
        for (int i = 0; i < texts; i++) {
            if (strncmp(labels[i], "[LOOP ", 6)) continue;
            const double *b = text_boxes[i];
            double size = (b[3] - b[1]) / 1.25;
            if (b[0] < left) left = b[0];
            if (b[0] + gfx_text_width(size, labels[i]) > right) right = b[0] + gfx_text_width(size, labels[i]);
            if (b[1] < top) top = b[1];
            if (b[3] > bottom) bottom = b[3];
        }
        assert(fabs((left + right)/2 - SCENE_W/2.0) < 1);
        assert(fabs((top + bottom)/2 - (panel_box[1] + panel_box[3])/2) < 8);
        reset_loop(&app.g, 0);
        paint(NULL);
        assert(color_of("[LOOP 1]") == 0xeaf5f6 && color_of("[LOOP 2]") == 0x66737d);
        /* 마지막 회차에서 시간이 끝난 뒤에는 모두 돌아갈 수 있다. */
        reset_loop(&app.g, 3);
        app.back = FAIL;
        paint(NULL);
        assert(color_of("[LOOP 4]") == 0xeaf5f6);
        app.g = keep;
        app.back = HOME;
    }
    app.screen = ENDING;
    paint("ending");
    assert(size_of("CONGRATULATIONS") >= 56 && size_of("Press to [ENTER]") < 30);
    assert(centered("CONGRATULATIONS") && centered("Press to [ENTER]") && middled());
    assert(left_of("CONGRATULATIONS") > 280 && right_end("CONGRATULATIONS") < 1000);
    assert(!has("ECHO LOOP") && !has("ALL STAGES") && !has("TOTAL"));
    /* 다 깬 뒤의 스테이지 선택에서는 마지막 줄도 CLEAR */
    {
        Save keep = app.save;
        app.save = (Save){.stage = LEVELS, .finished = LEVELS};
        app.exists = 1;
        app.screen = LOAD;
        app.back = HOME;
        paint(NULL);
        assert(!color_of("PLAYING") && color_of("CLEAR"));
        app.save = keep;
    }
    /* 시작 메뉴에는 부제와 설명 줄이 없다. */
    app.screen = HOME;
    paint(NULL);
    assert(has("ECHO LOOP") && has("NEW GAME"));
    assert(!has("A TIME-LOOP") && !has("Hold a plate") && !has("Use a number"));
    /* 시작 메뉴에서 연 종료 확인: 흰 글씨 QUIT? (Y/N) 하나만 */
    app.screen = QUIT;
    app.prev = HOME;
    paint("quit-home");
    assert(texts == 1 && polygons == 1);        /* 바탕과 질문뿐 */
    assert(color_of("QUIT? (Y/N)") == 0xeaf5f6);
    assert(size_of("QUIT? (Y/N)") >= 56 && centered("QUIT? (Y/N)"));
    double middle = top_of("QUIT? (Y/N)") + size_of("QUIT? (Y/N)")*1.25/2;
    assert(fabs(middle - SCENE_H/2.0) < 8);
    /* 다른 화면에서 연 종료 확인은 전과 같은 안내창 */
    app.prev = ENDING;
    paint(NULL);
    assert(size_of("QUIT? (Y/N)") < 30 && has("ELEMENTS"));
    /* 새 게임 확인: 제목과 초록 선은 두고, 메뉴 자리에 메뉴 크기의 흰 질문 */
    app.screen = NEWCHECK;
    paint("replace");
    const char *replace = "REPLACE SAVED GAME? (Y/N)";
    assert(texts == 2 && has("ECHO LOOP") && !has("NEW GAME") && !has("ELEMENTS"));
    assert(count(0x76f5d6) == 1);
    assert(color_of(replace) == 0xeaf5f6 && fabs(size_of(replace) - 30) < 0.5);
    assert(centered(replace) && top_of(replace) > top_of("ECHO LOOP") + 150);
    /* 리플레이 완료: 큰 제목과 Enter 안내만 */
    app.screen = NOTICE;
    snprintf(app.notice, sizeof app.notice, "%s", APP_REPLAY_DONE);
    paint("replay-done");
    assert(size_of("REPLAY COMPLETE") >= 56 && size_of("Press to [ENTER]") < 30);
    assert(centered("REPLAY COMPLETE") && centered("Press to [ENTER]") && middled());
    assert(!has("ECHO LOOP") && !has("ENTER CONTINUE") && !has("ESC QUIT") && !has("NEXT"));
    /* 최하단 상태 안내 줄은 없고, 조작 안내는 게임 화면에서만 보여 준다. */
    static const enum Screen others[] = {CHOICE, CLEAR, ENDING, NOTICE, QUIT, NEWCHECK, BAD};
    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) {
        app.screen = others[i];
        paint(NULL);
        assert(!bottom_bar() && !has("[WASD]"));
    }
    /* 가운데·오른쪽 정렬은 창이 알려 주는 실제 글자 폭을 따른다. */
    {
        Game keep = app.g;
        enum Screen screen = app.screen;
        app.screen = PLAY;
        app.g = (Game){.m = &app.maps[3]};
        reset_loop(&app.g, 2);
        for (glyph_width = 0.5; glyph_width < 0.75; glyph_width += 0.1) {
            paint(NULL);
            assert(centered("[WASD] MOVE") && centered("20:00"));
            assert(fabs(right_end("LOOP 3/4") - 1232) < 1);
        }
        glyph_width = 0.7;
        /* 폭이 제각각인 글꼴에서도 목록의 열이 맞는다. */
        app.screen = LOAD;
        app.back = HOME;
        paint(NULL);
        assert(column("REWINDS ") == LEVELS);
        assert(column("[") == LEVELS);
        /* 이름과 LEVEL 대신 별 다섯 칸: n번은 n개를 채우고 나머지는 테두리만 */
        assert(!has("Threshold") && !has("Convergence") && !has("LEVEL "));
        assert(star_shapes == 25 + 10 && star_count(0x07111d) == 10);
        assert(star_count(0x76f5d6) == 5);      /* 진행 중인 줄은 초록 */
        for (int row = 0; row < LEVELS; row++) {
            int hollow = 0;
            for (int i = 0; i < star_shapes; i++)
                hollow += star_colors[i] == 0x07111d &&
                          fabs(star_y[i] - star_y[0] - row*56) < 20;
            assert(hollow == LEVELS-1-row);
        }
        app.g = keep;
        app.screen = screen;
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
        /* 대기 화면에도 맵이 보이므로 글자까지 보여 준다. */
        app.screen = READY;
        paint(NULL);
        assert(has("NEXT 2"));
        /* 안내창이 맵을 가리는 화면에는 글자를 넣지 않는다. */
        app.screen = QUIT;
        paint(NULL);
        assert(!has("NEXT 2"));
        app.g = keep;
        app.screen = screen;
    }
    /* 문과 열린 문 기둥은 양옆 벽 또는 위아래 벽의 방향을 따른다. */
    for (int horizontal = 0; horizontal <= 1; horizontal++) {
        Map door = {.name = "Door", .id = 1, .w = 7, .h = 7, .limit = 150, .max = 1};
        for (int y = 0; y < 7; y++)
            for (int x = 0; x < 7; x++)
                door.tile[y][x] = (!x || !y || x == 6 || y == 6) ? '#' : '.';
        door.tile[3][3] = 'A';
        door.tile[horizontal ? 3 : 2][horizontal ? 2 : 3] = '#';
        door.tile[horizontal ? 3 : 4][horizontal ? 4 : 3] = '#';
        app.g = (Game){.m = &door};
        app.screen = PLAY;
        paint(horizontal ? "door-horizontal" : "door-vertical");
        double width = hypot(gate_top[2]-gate_top[0],gate_top[3]-gate_top[1]);
        double depth = hypot(gate_top[4]-gate_top[2],gate_top[5]-gate_top[3]);
        assert(horizontal ? width > depth*2 : depth > width*2);
        app.g.open[0] = 1;
        gate_post_count = 0;
        paint(horizontal ? "door-horizontal-open" : "door-vertical-open");
        assert(gate_post_count == 2 && count(0xe49a88) == 0);
        double dx = gate_posts[1][0]-gate_posts[0][0];
        double dy = gate_posts[1][1]-gate_posts[0][1];
        assert(fabs(dy/dx - (horizontal ? 0.24 : -0.54/0.62)) < 0.001);
    }
    /* 네 색의 Echo는 같은 투명도, 겹친 현재 플레이어는 선명하게 유지한다. */
    {
        Map m = {.name = "Echoes", .id = 5, .w = 9, .h = 7, .limit = 250, .max = 5};
        for (int y = 0; y < m.h; y++)
            for (int x = 0; x < m.w; x++)
                m.tile[y][x] = (!x || !y || x == m.w-1 || y == m.h-1) ? '#' : '.';
        app.g = (Game){.m = &m, .round = 4};
        for (int i = 0; i < ROUNDS; i++) app.g.actor[i] = (Pos){i+1,3};
        app.screen = PLAY;
        paint("translucent-echoes");
        assert(echo_groups == 4 && count(0xf1f5f6) == 1);
        for (int i = 0; i < 4; i++) assert(fabs(echo_opacity[i]-0.60) < 0.0001);
        app.screen = REPLAY;
        paint(NULL);
        assert(echo_groups == 4);
        app.g.actor[4] = app.g.actor[0];
        paint(NULL);
        assert(echo_groups == 3 && echo_opacity[0] == 0 && count(0xf1f5f6) == 1);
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
    assert(count(0xe49a88) == PLATES);      /* 닫힌 문 여섯 개를 모두 그린다. */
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
    /* 리플레이 목록에도 부제와 안내 줄은 없고, 진행 상태는 보이지 않는다. */
    assert(has("ECHO LOOP") && !color_of("PLAYING") && !color_of("READY"));
    assert(!has("REPLAY ARCHIVE") && !has("Use a number"));
    memset(&app, 0, sizeof app);
    paint(NULL);
    assert(has("NEW GAME") && !has("CONTINUE") && !has("[4]"));
    puts("PASS: scene bounds, gates, actors, overlap priority and all screens");
    return 0;
}
