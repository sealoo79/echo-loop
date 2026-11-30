#include "app.h"
#include "clock.h"
#include "keys.h"
#include "map.h"
#include "session.h"
#include "sim.h"
#include "store.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* 2D 터미널과 2.5D 창이 함께 쓰는 게임 상태와 화면 흐름 */
App app = {.storage_ok = 1, .pending = '.'};

int app_boot(void)
{
    for (int i = 0; i < LEVELS; i++)
        if (!read_map(&app.maps[i], i + 1))
            return 0;

    app.storage_ok = store_init();
    /* 다른 게임이 켜져 있으면 저장 파일은 읽기만 한다. */
    int busy = app.storage_ok && !store_lock();
    if (busy)
        app.storage_ok = 0;
    int saved = load_save(&app.save);
    app.exists = saved == 1;
    app.screen = saved < 0 ? BAD : HOME;

    /* 시작 메뉴 뒤에도 맵을 그릴 수 있도록 1번 맵의 시작 상태를 둔다. */
    app.g = (Game){.m = &app.maps[0]};
    reset_loop(&app.g, 0);
    if (busy)
        app_message("ANOTHER ECHO LOOP IS RUNNING - SAVE DISABLED", app.screen);
    session_timing();
    return 1;
}

void app_begin_splash(int64_t now_ms)
{
    app.splash_next = app.screen;
    app.splash_started = now_ms;
    app.splash_elapsed = 0;
    app.screen = SPLASH;
    session_timing();
}

void app_advance(int64_t now_ms)
{
    if (app.screen == SPLASH) {
        int64_t elapsed = now_ms > app.splash_started ? now_ms - app.splash_started : 0;
        int duration = APP_SPLASH_MS + APP_SPLASH_READY_MS;
        app.splash_elapsed = elapsed < duration ? (int)elapsed : duration;
        if (elapsed >= duration) {
            app.screen = app.splash_next;
            session_timing();
        }
        return;
    }
    while ((app.screen == PLAY || app.screen == REPLAY) && now_ms >= app.due) {
        app.due += TICK_MS;
        session_tick();
    }
}

void app_pause(void)
{
    session_timing();
}

void app_message(const char *s, enum Screen next)
{
    snprintf(app.notice, sizeof app.notice, "%s", s);
    app.after = next;
    app.screen = NOTICE;
}

int app_replay_done(void)
{
    return app.screen == NOTICE && strcmp(app.notice, APP_REPLAY_DONE) == 0;
}

int app_quit_on_home(void)
{
    return app.screen == QUIT && app.prev == HOME;
}

static int lower(int c)
{
    return c >= 0 && c < 256 ? tolower(c) : c;
}

int app_playing(int n)
{
    if (!app.exists || n != app.save.stage)
        return 0;
    /* 마지막 스테이지는 깬 뒤에도 번호가 남으므로, 남은 회차나 되돌리기가 있을 때만 진행 중이다. */
    if (n == LEVELS && app.save.finished == LEVELS)
        return app.save.done || app.save.current;
    return 1;
}

/* LOAD에서 고른 스테이지 시작. 진행 중이던 스테이지면 저장된 회차부터 이어 한다. */
static void play_stage(int n)
{
    if (app_playing(n) && app.storage_ok)
        session_resume();
    else if (n <= app.save.finished)
        app.screen = CHOICE;
    else if (n == app.save.finished + 1)
        session_enter_map(n);
}

/* ESC: 지금 화면에서 한 단계 뒤로 */
static void on_escape(void)
{
    switch (app.screen) {
    case QUIT:
        app.screen = app.prev;
        session_timing();
        break;
    case REPLAY:
    case CHOICE:
        app.screen = LOAD;
        break;
    case LOAD:
    case NEWCHECK:
        app.screen = HOME;
        break;
    case REWIND:
        app.screen = app.back;
        session_timing();
        break;
    case READY:
    case PLAY:
    case FAIL:
        /* 게임 중에는 스테이지 선택으로. 진행 중인 회차는 버리고 끝난 회차 기록은 남긴다. */
        session_stop_echoes();
        app.back = HOME;
        app.screen = LOAD;
        break;
    case CLEAR:
    case ENDING:
        break;      /* 클리어 창과 마지막 축하 창은 Enter로만 넘어간다. */
    default:
        /* 리플레이 완료 화면은 Enter로만 넘어간다. */
        if (app_replay_done())
            break;
        app.prev = app.screen;
        app.screen = QUIT;
        break;
    }
}

void app_input(int c)
{
    if (app.screen == SPLASH)
        return;
    c = lower(c);
    if (c == 27) {
        on_escape();
        return;
    }

    switch (app.screen) {
    case HOME:
        if (c == '1' || c == '\n') {
            if (app.exists)
                app.screen = NEWCHECK;
            else
                session_start_new();
        } else if (app.exists && c == '2') {
            session_resume();
        } else if (app.exists && (c == '3' || (c == '4' && app.save.finished))) {
            app.back = c == '4' ? REPLAY : HOME;
            app.screen = LOAD;
        }
        break;
    case NEWCHECK:
        if (c == 'y')
            session_start_new();
        else if (c == 'n')
            app.screen = HOME;
        break;
    case BAD:
        if (c == 'y') {
            backup_save();
            session_start_new();
        } else if (c == 'n') {
            app.closed = 1;
        }
        break;
    case READY:
        if (c == '\n') {
            app.screen = PLAY;
            session_timing();
        }
        break;
    case PLAY:
        if (c == 'o') {
            session_end_round();
        } else if (c == 'p') {
            app.screen = REWIND;
            app.back = PLAY;
        } else if (c > 0 && c < 128 && is_action(c)) {
            app.pending = (char)c;
        }
        break;
    case FAIL:
        /* Enter와 P는 회차 선택창을 연다. */
        if (c == 'p' || c == '\n') {
            app.screen = REWIND;
            app.back = FAIL;
            break;
        }
        /* fall through */
    case REWIND:
        if (c >= '1' && c <= '1' + app.g.round)
            session_rewind_to(c - '1');
        break;
    case CLEAR:
        if (c == '\n')
            session_enter_map(app.save.stage);
        break;
    case ENDING:
        if (c == '\n') {
            app.back = HOME;
            app.screen = LOAD;
        }
        break;
    case LOAD:
        if (c >= '1' && c <= '5') {
            app.pick = c - '0';
            if (app.back == REPLAY) {
                if (app.pick <= app.save.finished)
                    session_replay_stage();
            } else {
                play_stage(app.pick);
            }
        }
        break;
    case CHOICE:
        if (c == '1')
            session_enter_map(app.pick);
        else if (c == '2')
            session_replay_stage();
        break;
    case NOTICE:
        if (c == '\n') {
            app.screen = app.after;
            session_timing();
        }
        break;
    case QUIT:
        if (c == 'y') {
            app.closed = 1;
        } else if (c == 'n') {
            app.screen = app.prev;
            session_timing();
        }
        break;
    default:
        break;
    }
}

void app_key_down(int c)
{
    c = lower(c);
    /* K는 누르고 있어도 한 번만 든다. */
    if (app.screen == PLAY && is_action(c) && c != 'k')
        keys_down(c);
    app_input(c);
}

void app_key_up(int c)
{
    keys_up(lower(c));
}
