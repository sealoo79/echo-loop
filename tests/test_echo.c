#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "echo.h"
#include "map.h"
#include "session.h"
#include "app.h"
#include "store.h"

#include <assert.h>
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <poll.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>

static int solve(int stage, int use_fork, int interrupt)
{
    Map map;
    assert(read_map(&map, stage));
    Game g = {.m = &map};
    EchoPool pool = {0};
    char path[64], line[TICKS + 3];
    snprintf(path, sizeof path, "maps/solutions/%d.txt", stage);
    FILE *in = fopen(path, "r");
    assert(in);
    for (int r = 0; fgets(line, sizeof line, in); r++) {
        assert(r < map.max);
        reset_loop(&g, r);
        if (use_fork)
            echo_start(&pool, &g);
        for (int i = 0; i < r; i++)
            assert((pool.workers[i].pid > 0) == use_fork);
        if (interrupt && r == 1)
            assert(kill(pool.workers[0].pid, SIGKILL) == 0);
        int n = (int)strcspn(line, "\n");
        assert(n > 0 && n <= map.limit);
        memcpy(g.track[r].keys, line, n);
        g.track[r].n = n;
        for (int t = 0; t < n; t++) {
            Action actions[ROUNDS - 1];
            echo_actions(&pool, &g, actions);
            for (int i = 0; i < r; i++)
                assert(actions[i] == g.track[i].keys[t]);
            assert(!g.won);
            step(&g, line[t], actions);
        }
        echo_stop(&pool);
        assert(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    }
    assert(!ferror(in) && fclose(in) == 0 && g.won);
    return g.tick;
}

static int fd_count(void)
{
    DIR *dir = opendir("/dev/fd");
    assert(dir);
    int count = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)))
        if (entry->d_name[0] >= '0' && entry->d_name[0] <= '9')
            count++;
    assert(closedir(dir) == 0);
    return count;
}

static void test_pipe_and_timeout(void)
{
    Map map;
    assert(read_map(&map, 2));
    Game g = {.m = &map};
    reset_loop(&g, 1);
    memset(g.track[0].keys, 'd', TICKS);
    /* 자식에게 무관한 쓰기 끝이 남으면 부모가 EOF를 받지 못한다. */
    int extra[2];
    assert(pipe(extra) == 0);
    EchoPool pool = {0};
    echo_start(&pool, &g);
    assert(close(extra[1]) == 0);
    struct pollfd pipe_end = {.fd = extra[0], .events = POLLIN};
    assert(poll(&pipe_end, 1, 2000) == 1);
    char byte;
    assert(read(extra[0], &byte, 1) == 0 && close(extra[0]) == 0);
    pid_t pid = pool.workers[0].pid;
    assert(pid > 0);

    /* 자식은 fork 당시의 기록, 부모는 수정된 기록을 본다. */
    memset(g.track[0].keys, 'a', TICKS);
    Action key = '.';
    for (; g.tick < map.limit && key != 'd'; g.tick++)
        echo_actions(&pool, &g, &key);
    assert(key == 'd');

    assert(kill(pid, SIGSTOP) == 0);
    int status;
    assert(waitpid(pid, &status, WUNTRACED) == pid && WIFSTOPPED(status));
    echo_actions(&pool, &g, &key);
    assert(key == 'a');
    /* 정지한 자식은 SIGTERM만으로 끝날 수 없다. */
    echo_stop(&pool);
    assert(waitpid(pid, NULL, WNOHANG) == -1 && errno == ECHILD);
}

int main(void)
{
    /* 되돌리기가 저장 파일을 쓰므로, 실제 저장을 건드리지 않게 임시 폴더에서 실행한다. */
    char root[1024], maps[1100];
    int cwd = open(".", O_RDONLY);
    assert(cwd >= 0 && getcwd(root, sizeof root));
    snprintf(maps, sizeof maps, "%s/maps", root);
    char tmp[] = "/tmp/echo-echo-XXXXXX";
    assert(mkdtemp(tmp) && chdir(tmp) == 0 && symlink(maps, "maps") == 0);
    assert(store_init());

    int before = fd_count();
    test_pipe_and_timeout();
    for (int stage = 1; stage <= LEVELS; stage++) {
        int ticks = solve(stage, 0, 0);
        assert(solve(stage, 1, 0) == ticks);
        assert(solve(stage, 1, 1) == ticks);
    }
    Map map;
    assert(read_map(&map, 2));
    app.g.m = &map;
    session_rewind_to(2);
    assert(waitpid(-1, NULL, WNOHANG) == 0);
    session_rewind_to(0);
    assert(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    session_set_no_fork(1);
    session_rewind_to(2);
    assert(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    session_stop_echoes();
    assert(fd_count() == before);
    assert(unlink("save/session") == 0 && rmdir("save") == 0 && unlink("maps") == 0);
    assert(fchdir(cwd) == 0 && close(cwd) == 0 && rmdir(tmp) == 0);
    puts("PASS: five solutions with fork, no-fork and a killed Echo; rewind cleanup");
    return 0;
}
