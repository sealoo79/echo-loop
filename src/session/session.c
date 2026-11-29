#include "session.h"
#include "app.h"
#include "clock.h"
#include "echo.h"
#include "keys.h"
#include "sim.h"
#include "store.h"

#include <string.h>

static EchoPool echoes;
static int no_fork;

void session_set_no_fork(int enabled)
{
    no_fork = enabled;
}

void session_stop_echoes(void)
{
    echo_stop(&echoes);
}

static void begin_round(int round)
{
    reset_loop(&app.g, round);
    if (!no_fork)
        echo_start(&echoes, &app.g);
    else
        echo_stop(&echoes);
}

void session_timing(void)
{
    app.due = clock_now_ms() + TICK_MS;
    app.pending = '.';
    keys_clear();
}

int session_checkpoint(void)
{
    if (!app.storage_ok || !put_save(&app.save)) {
        app.storage_ok = 0;
        return 0;
    }
    app.exists = 1;
    return 1;
}

/* n 스테이지 1회차부터 시작 (대기 화면) */
void session_enter_map(int n)
{
    app.save.stage = n;
    app.save.done = 0;
    app.save.current = 0;
    app.g = (Game){.m = &app.maps[n - 1]};
    begin_round(0);
    if (session_checkpoint())
        trim(n, 0);
    app.screen = READY;
    session_timing();
}

void session_start_new(void)
{
    app.save = (Save){0};
    app.storage_ok = store_init();
    session_enter_map(1);
}

/* 저장된 끝난 회차들을 불러와 다음 회차부터 이어서 */
void session_resume(void)
{
    session_stop_echoes();
    app.g = (Game){.m = &app.maps[app.save.stage - 1]};
    if (app.save.done > app.g.m->max) {
        app.screen = BAD;
        return;
    }
    int n = app.save.done, err = 0;
    for (int i = 0; i < n; i++) {
        err = get_track(&app.g, i);
        if (err < 0) {
            /* 맵이 바뀌었으면 1회차부터, 기록이 손상됐으면 그 직전 회차까지 */
            n = err == -2 ? 0 : i;
            app.save.done = n;
            if (session_checkpoint())
                trim(app.save.stage, n);
            break;
        }
    }
    if (n == app.g.m->max) {
        reset_loop(&app.g, n - 1);
        app.screen = FAIL;
    } else {
        begin_round(n);
        app.screen = READY;
    }
    if (err < 0)
        app_message(err == -2 ? "MAP CHANGED - stage restarts at loop 1."
                              : "DAMAGED RECORD - restored the last valid loop.",
                    app.screen);
    session_timing();
}

/* r 회차부터 다시. 저장을 먼저 고친 뒤 그 뒤 기록을 지운다. */
void session_rewind_to(int r)
{
    app.save.done = r;
    app.save.current++;
    if (session_checkpoint())
        trim(app.save.stage, r);
    begin_round(r);
    app.screen = PLAY;
    session_timing();
}

void session_replay_stage(void)
{
    session_stop_echoes();
    app.g = (Game){.m = &app.maps[app.pick - 1]};
    int e = get_replay(&app.g, &app.movie);
    if (e < 0) {
        app_message(e == -2 ? "MAP CHANGED - replay unavailable."
                            : "REPLAY FILE DAMAGED OR MISSING",
                    LOAD);
    } else {
        app.screen = REPLAY;
        session_timing();
    }
}

/* 시간 만료와 수동 종료가 같은 저장·회차 전환 순서를 사용한다. */
static void finish_round(void)
{
    if (app.storage_ok && !put_track(&app.g, app.g.round))
        app.storage_ok = 0;
    app.save.done = app.g.round + 1;
    session_checkpoint();
    if (app.save.done == app.g.m->max) {
        session_stop_echoes();
        app.screen = FAIL;
    } else {
        begin_round(app.save.done);
    }
}

void session_end_round(void)
{
    if (app.screen != PLAY || app.g.won)
        return;
    Track *track = &app.g.track[app.g.round];
    int tick = app.g.tick;
    memset(track->keys + tick, '.', (size_t)(app.g.m->limit - tick));
    track->n = app.g.m->limit;
    finish_round();
    session_timing();
}

void session_tick(void)
{
    int replay = app.screen == REPLAY;
    int t = app.g.tick, r = app.g.round;
    if (!app.g.won && t < app.g.m->limit) {
        Action echo[ROUNDS - 1];
        echo_actions(&echoes, &app.g, echo);

        Action player;
        if (replay) {
            player = app.movie.keys[t];
        } else {
            player = app.pending != '.' ? app.pending : keys_action();
            app.g.track[r].keys[t] = player;
            app.g.track[r].n = t + 1;
        }
        step(&app.g, player, echo);
    }
    app.pending = '.';

    if (replay) {
        if (app.g.won || app.g.tick >= app.movie.n)
            app_message(app.g.won && app.g.tick == app.movie.n ? "REPLAY COMPLETE"
                                                               : "REPLAY RESULT DIFFERS",
                        LOAD);
        return;
    }

    if (app.g.won) {
        session_stop_echoes();
        if (app.storage_ok && !put_replay(&app.g))
            app.storage_ok = 0;
        app.save.rewinds[app.save.stage - 1] = app.save.current;
        if (app.save.finished < app.save.stage)
            app.save.finished = app.save.stage;
        app.save.done = 0;
        int last = app.save.stage == LEVELS;
        if (!last)
            app.save.stage++;
        app.save.current = 0;
        session_checkpoint();
        app.screen = last ? ENDING : CLEAR;
        return;
    }

    if (app.g.tick == app.g.m->limit)
        finish_round();
}
