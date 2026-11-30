#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "keys.h"
#include "session.h"
#include "store.h"

#include <assert.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* 누른 채로 한 틱을 진행한다. */
static void hold_tick(char action)
{
    app_key_down(action);
    app_advance(app.due);
    app_key_up(action);
}

static void idle_tick(void)
{
    app_advance(app.due);
}

static Pos player(void)
{
    return app.g.actor[app.g.round];
}

static void test_keys(void)
{
    keys_clear();
    assert(keys_action() == '.');
    keys_down('d');
    keys_down('w');
    assert(keys_action() == 'w');
    keys_up('w');
    assert(keys_action() == 'd');
    keys_down(-1);
    keys_down(1000);
    keys_up(-1);
    keys_up(1000);
    assert(keys_action() == 'd');
    keys_clear();
    assert(keys_action() == '.');
}

static void test_start(void)
{
    assert(app_boot());
    assert(app.screen == HOME && !app.exists && app.storage_ok);
    assert(app.g.m == &app.maps[0] && app.g.round == 0 && app.g.tick == 0);

    app_input('1');
    assert(app.screen == READY);

    /* 대기 화면에서는 키를 눌러도 움직이지 않고, 눌린 상태로 남지 않는다. */
    app_key_down('d');
    assert(keys_action() == '.');
    app_advance(app.due);
    assert(app.g.tick == 0);

    app_input('\n');
    assert(app.screen == PLAY);

    /* 기준 시각 전에는 틱이 진행되지 않는다. */
    app_advance(app.due - 1);
    assert(app.g.tick == 0);
}

/* 1회차: 키를 누르고 있으면 계속 이동해 발판까지 간 뒤 기다린다. */
static void test_first_round(void)
{
    Pos start = player();
    app_key_down('D');
    for (int i = 0; i < 3; i++)
        idle_tick();
    app_key_up('d');
    assert(player().x == start.x + 3 && player().y == start.y);

    app_key_down('w');
    for (int i = 0; i < 3; i++)
        idle_tick();
    app_key_up('w');
    assert(player().x == start.x + 3 && player().y == start.y - 3);

    idle_tick();
    assert(player().x == start.x + 3 && player().y == start.y - 3);

    /* K는 누르고 있어도 한 번만 기록된다. 계속 들었다 놓지 않게 한다. */
    int tick = app.g.tick;
    app_key_down('K');
    idle_tick();
    idle_tick();
    app_key_up('k');
    assert(app.g.track[0].keys[tick] == 'k' && app.g.track[0].keys[tick + 1] == '.');

    while (app.g.round == 0)
        idle_tick();
    assert(app.screen == PLAY && app.g.round == 1 && app.g.tick == 0);
}

static void test_rewind(void)
{
    /* 뗌 신호가 없는 입력은 한 틱만 움직인다. */
    Pos start = player();
    app_input('d');
    idle_tick();
    idle_tick();
    assert(player().x == start.x + 1);

    app_input('t');
    assert(app.screen == PLAY);
    app_input('p');
    assert(app.screen == REWIND);
    int tick = app.g.tick;
    idle_tick();
    assert(app.g.tick == tick);
    app_input('2');
    assert(app.screen == PLAY && app.g.round == 1 && app.g.tick == 0);
    assert(app.save.current == 1);

    app_key_down('P');
    assert(app.screen == REWIND);
    app_input(27);
    assert(app.screen == PLAY && app.save.current == 1);

    app.screen = FAIL;
    app_input('t');
    assert(app.screen == FAIL);
    /* TIME OVER에서 Enter는 회차 선택창을 연다. */
    app_input('\n');
    assert(app.screen == REWIND && app.back == FAIL);
    app_input(27);
    assert(app.screen == FAIL);
    app_input('P');
    assert(app.screen == REWIND);
    app_input(27);
    assert(app.screen == FAIL);
    app.screen = PLAY;
}

static void test_pause(void)
{
    app_key_down('d');
    app.pending = 'd';
    app_pause();
    assert(keys_action() == '.' && app.pending == '.' && app.g.tick == 0);
}

static void test_manual_end(void)
{
    for (int mode = 0; mode <= 1; mode++) {
        session_set_no_fork(mode);
        session_start_new();
        app_input('o');
        assert(app.screen == READY && app.g.round == 0);
        app_input('\n');
        hold_tick('d');
        hold_tick('d');
        Pos end = player();
        app_key_down('w');
        app_input('O');
        assert(app.screen == PLAY && app.g.round == 1 && app.g.tick == 0);
        assert(app.save.done == 1 && app.save.current == 0);
        assert(keys_action() == '.' && app.pending == '.');
        int limit = app.g.m->limit;
        assert(app.g.track[0].n == limit);
        assert(app.g.track[0].keys[0] == 'd' && app.g.track[0].keys[1] == 'd');
        for (int t = 2; t < limit; t++) assert(app.g.track[0].keys[t] == '.');
        Save saved;
        assert(load_save(&saved) == 1 && saved.done == 1);
        session_resume();
        assert(app.screen == READY && app.g.round == 1);
        app_input('\n');
        for (int t = 0; t < 8; t++) idle_tick();
        assert(app.g.actor[0].x == end.x && app.g.actor[0].y == end.y);
        app_input('o');
        assert(app.screen == FAIL && app.save.done == 2);
        app_input('o');
        assert(app.screen == FAIL && app.save.done == 2);
        session_resume();
        assert(app.screen == FAIL);
        app_input('1');
        assert(app.screen == PLAY && app.g.round == 0);
        app_input('o');
        assert(app.g.round == 1 && app.g.tick == 0);
        for (int t = 0; t < limit; t++) assert(app.g.track[0].keys[t] == '.');
        app.storage_ok = 0;
        app_input('o');
        assert(app.screen == FAIL && !app.storage_ok);
        session_stop_echoes();

        session_start_new();
        app_input('\n');
        for (int i = 0; i < 3; i++) hold_tick('d');
        for (int i = 0; i < 3; i++) hold_tick('w');
        app_input('o');
        for (int i = 0; i < 10; i++) idle_tick();
        for (int i = 0; i < 24; i++) hold_tick('d');
        assert(app.screen == CLEAR);
        int cleared_tick = app.g.tick;
        app.pick = 1;
        session_replay_stage();
        app_input('o');
        assert(app.screen == REPLAY);
        while (app.screen == REPLAY) idle_tick();
        assert(app.screen == NOTICE && app.g.won && app.g.tick == cleared_tick);
        assert(strcmp(app.notice, "REPLAY COMPLETE") == 0);
        /* 리플레이 완료 화면에서는 Esc가 종료 확인을 열지 않는다. */
        assert(app.screen == NOTICE);
        app_input(27);
        assert(app.screen == NOTICE && !app.closed);
        app_input('\n');
        assert(app.screen == LOAD);
        /* 다른 안내에서는 지금처럼 Esc가 종료 확인을 연다. */
        app_message("MAP CHANGED - replay unavailable.", LOAD);
        app_input(27);
        assert(app.screen == QUIT);
        app_input('n');
        assert(app.screen == NOTICE);
        app_message(APP_REPLAY_DONE, LOAD);
        session_stop_echoes();
    }
}

/* 2회차: Echo가 발판을 누르는 동안 문을 지나 출구에 도착한다. */
static void test_clear_and_quit(void)
{
    for (int i = 0; i < 10; i++)
        idle_tick();
    while (app.screen == PLAY)
        hold_tick('d');
    assert(app.screen == CLEAR && app.g.won && app.g.tick == 34);
    assert(app.save.finished == 1 && app.save.rewinds[0] == 1);

    /* 클리어 창에서는 Esc가 종료 확인을 열지 않는다. */
    app_input(27);
    assert(app.screen == CLEAR && !app.closed);

    app_input('\n');
    assert(app.screen == READY && app.save.stage == 2);

    /* 대기·플레이 중 Esc는 스테이지 선택으로, 시작 메뉴에서 Esc는 종료 확인 */
    app_input(27);
    assert(app.screen == LOAD && app.back == HOME);
    app_input(27);
    assert(app.screen == HOME);
    app_input(27);
    assert(app.screen == QUIT);
    app_input('N');
    assert(app.screen == HOME && !app.closed);
}

/* 플레이 도중 Esc로 나갔다가 같은 스테이지를 고르면 저장된 회차부터 이어 한다. */
static void test_escape_and_resume(void)
{
    app_input('2');
    assert(app.screen == READY && app.g.m->id == 2 && app.g.round == 0);
    app_input('\n');
    while (app.g.round == 0)
        idle_tick();
    for (int i = 0; i < 5; i++)
        hold_tick('d');
    assert(app.screen == PLAY && app.g.round == 1 && app.g.tick == 5);

    app_input(27);
    assert(app.screen == LOAD && app.back == HOME && app.save.done == 1);
    idle_tick();
    assert(app.screen == LOAD);

    app_input('2');
    assert(app.screen == READY && app.g.m->id == 2);
    assert(app.g.round == 1 && app.g.tick == 0 && app.g.track[0].n == app.g.m->limit);

    /* 회차 선택 화면에서도 Esc는 스테이지 선택으로 간다. */
    app.screen = FAIL;
    app_input(27);
    assert(app.screen == LOAD);
    app_input(27);
    app_input(27);
    assert(app.screen == QUIT);
    app_input('y');
    assert(app.closed);
}

static void test_continue(void)
{
    app = (App){0};
    assert(app_boot());
    assert(app.screen == HOME && app.exists && !app.closed);
    app_input('2');
    assert(app.screen == READY && app.g.m->id == 2 && app.g.round == 1);
}

static void remove_saves(void)
{
    DIR *dir = opendir("save");
    assert(dir);
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
            continue;
        char path[512];
        snprintf(path, sizeof path, "save/%s", entry->d_name);
        assert(unlink(path) == 0);
    }
    assert(closedir(dir) == 0 && rmdir("save") == 0);
}

/* 마지막 스테이지의 축하 창: Enter는 게임을 끝내지 않고 스테이지 선택으로 간다. */
static void test_ending(void)
{
    app.exists = app.storage_ok = 1;
    app.save = (Save){.stage = LEVELS, .finished = LEVELS};
    app.back = REPLAY;
    app.screen = ENDING;
    app_input('x');
    assert(app.screen == ENDING);
    app_input(27);      /* 마지막 축하 창도 Esc를 받지 않는다. */
    assert(app.screen == ENDING && !app.closed);
    app_input('\n');
    assert(app.screen == LOAD && app.back == HOME && !app.closed);
    /* 다 깬 마지막 스테이지는 진행 중이 아니므로 다시 하기 선택창이 열린다. */
    assert(!app_playing(LEVELS));
    app_input('5');
    assert(app.screen == CHOICE && app.pick == LEVELS);
    /* 다시 하던 도중이면 진행 중이다. */
    app.save.done = 1;
    assert(app_playing(LEVELS) && !app_playing(1));
    app.save.done = 0;
    app.save.current = 1;
    assert(app_playing(LEVELS));
    app.save = (Save){.stage = 3, .finished = 2};
    assert(app_playing(3) && !app_playing(2) && !app_playing(4));
}

int main(void)
{
    /* 실제 저장 파일을 건드리지 않도록 임시 폴더에서 실행한다. */
    char root[1024], maps[1100];
    int cwd = open(".", O_RDONLY);
    assert(cwd >= 0 && getcwd(root, sizeof root));
    snprintf(maps, sizeof maps, "%s/maps", root);
    char tmp[] = "/tmp/echo-flow-XXXXXX";
    assert(mkdtemp(tmp) && chdir(tmp) == 0 && symlink(maps, "maps") == 0);

    session_set_no_fork(1);
    test_keys();
    test_start();
    test_first_round();
    test_rewind();
    test_pause();
    test_clear_and_quit();
    test_escape_and_resume();
    test_continue();
    test_manual_end();
    test_ending();
    session_stop_echoes();

    remove_saves();
    assert(unlink("maps") == 0);
    assert(fchdir(cwd) == 0 && close(cwd) == 0 && rmdir(tmp) == 0);
    puts("PASS: keys, boot, held movement, rewind, pause, clear, quit, escape to stages and continue");
    return 0;
}
