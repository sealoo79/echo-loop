#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "map.h"
#include "session.h"
#include "sim.h"
#include "store.h"

#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* 한 줄이 한 회차다. 회차 전환과 저장은 실제 플레이와 같이 세션에 맡긴다. */
static int play_solution(int stage, FILE *solution)
{
    session_enter_map(stage);
    assert(app.screen == READY && app.storage_ok);
    app.screen = PLAY;
    char line[TICKS + 2];
    int round = 0;
    while (fgets(line, sizeof line, solution)) {
        size_t n = strcspn(line, "\n");
        assert(line[n] == '\n' && n > 0 && n <= (size_t)app.g.m->limit);
        for (size_t t = 0; t < n; t++) {
            assert(app.screen == PLAY && app.g.round == round && app.g.tick == (int)t);
            assert(is_action(line[t]));
            app.pending = line[t];
            session_tick();
        }
        round++;
    }
    assert(!ferror(solution) && round == app.g.round + 1);
    assert(app.screen == (stage == LEVELS ? ENDING : CLEAR));
    assert(app.g.won && app.storage_ok);
    return app.g.tick;
}

static void check_movie(int stage, int ticks)
{
    app.pick = stage;
    session_replay_stage();
    for (int t = 0; t < ticks; t++) {
        assert(app.screen == REPLAY && app.g.tick == t);
        session_tick();
    }
    assert(app.screen == NOTICE && app.g.won && app.g.tick == ticks);
    assert(strcmp(app.notice, "REPLAY COMPLETE") == 0);
}

int main(void)
{
    int cwd = open(".", O_RDONLY);
    assert(cwd >= 0);
    for (int i = 0; i < LEVELS; i++)
        assert(read_map(&app.maps[i], i + 1));
    char tmp[] = "/tmp/echo-replay-XXXXXX";
    assert(mkdtemp(tmp) && chdir(tmp) == 0);

    for (int stage = 1; stage <= LEVELS; stage++) {
        char path[64];
        snprintf(path, sizeof path, "maps/solutions/%d.txt", stage);
        int fd = openat(cwd, path, O_RDONLY);
        assert(fd >= 0);
        FILE *solution = fdopen(fd, "r");
        assert(solution);
        int ticks[2];
        for (int no_fork = 0; no_fork <= 1; no_fork++) {
            session_set_no_fork(no_fork);
            app.storage_ok = store_init();
            assert(app.storage_ok);
            ticks[no_fork] = play_solution(stage, solution);
            check_movie(stage, ticks[no_fork]);
            trim(stage, 0);
            snprintf(path, sizeof path, "save/stage%d.replay", stage);
            assert(unlink(path) == 0);
            rewind(solution);
        }
        assert(fclose(solution) == 0 && ticks[0] == ticks[1]);
        printf("Stage %d: fork, no-fork and saved replay clear in %d ticks\n", stage, ticks[0]);
    }
    session_stop_echoes();
    assert(unlink("save/session") == 0 && rmdir("save") == 0);
    assert(fchdir(cwd) == 0 && close(cwd) == 0 && rmdir(tmp) == 0);
    return 0;
}
