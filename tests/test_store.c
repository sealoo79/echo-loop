#define _DARWIN_C_SOURCE

#define _POSIX_C_SOURCE 200809L
#include "store.h"
#include "app.h"
#include "session.h"
#include "sim.h"
#include "echo.h"

#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

static void damage(const char *path)
{
    int fd = open(path, O_WRONLY);
    assert(fd >= 0 && lseek(fd, 4, SEEK_SET) == 4);
    assert(write(fd, "!", 1) == 1 && close(fd) == 0);
}

static Game recorded(const Map *m)
{
    Game g = {.m = m};
    for (int r = 0; r < 3; r++) {
        g.track[r].n = m->limit;
        memset(g.track[r].keys, '.', (size_t)m->limit);
        g.track[r].keys[0] = 'd';
        assert(put_track(&g, r));
    }
    return g;
}

static void restore_app(const Map *m)
{
    memset(&app, 0, sizeof app);
    app.maps[0] = *m;
    app.storage_ok = 1;
    assert(load_save(&app.save) == 1);
    session_resume();
}

static void test_trim_and_damaged_track(void)
{
    /* 저장 복원과 되돌리기 */
    Map map = {.name = "Rewind", .id = 2, .hash = 42, .limit = 10, .max = 5};
    Game g = recorded(&map);
    Save s = {.stage = 2, .done = 1, .finished = 1};
    assert(put_save(&s));
    Save v;
    assert(load_save(&v) == 1 && v.done == 1);
    trim(2, 1);

    assert(get_track(&g, 0) == 1 && get_track(&g, 1) < 0);

    /* 손상된 기록 */
    FILE *f = fopen("save/stage2-loop1.rec", "wb");
    assert(f);
    fputs("broken", f);
    fclose(f);
    assert(get_track(&g, 0) < 0);
}

/* 자식 프로세스에서 확인하고, 모두 맞으면 종료 코드 0 */
static void in_child(int (*check)(void))
{
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0)
        _exit(check() ? 0 : 1);
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static int locked_by_parent(void)
{
    Save s = {.stage = 1, .current = 9};
    return !store_lock() && !store_init() && !put_save(&s);
}

/* Echo 자식처럼 물려받은 디스크립터를 모두 닫는다. */
static int close_inherited(void)
{
    for (int fd = 3; fd < 64; fd++)
        close(fd);
    return 1;
}

/* 잠금을 잡은 채 부모의 신호를 기다리는 자식. 두 번째 게임의 상대 역할 */
static pid_t hold_lock(int *release)
{
    int ready[2], stop[2];
    assert(pipe(ready) == 0 && pipe(stop) == 0);
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0) {
        close(ready[0]);
        close(stop[1]);
        char c = (char)store_lock();
        if (write(ready[1], &c, 1) != 1 || read(stop[0], &c, 1) < 0)
            _exit(1);
        _exit(0);
    }
    char locked = 0;
    assert(close(ready[1]) == 0 && close(stop[0]) == 0);
    assert(read(ready[0], &locked, 1) == 1 && locked == 1 && close(ready[0]) == 0);
    *release = stop[1];
    return child;
}

static size_t file_bytes(const char *path, unsigned char *data, size_t max)
{
    int fd = open(path, O_RDONLY);
    assert(fd >= 0);
    ssize_t n = read(fd, data, max);
    assert(n > 0 && (size_t)n < max && close(fd) == 0);
    return (size_t)n;
}

static void test_lock_between_processes(void)
{
    assert(store_lock() && store_lock());
    in_child(locked_by_parent);
    /* 자식이 물려받은 디스크립터를 닫아도 부모의 잠금은 남는다. */
    in_child(close_inherited);
    in_child(locked_by_parent);

    /* 실제 Echo 자식이 떠 있어도 잠금은 부모에게만 있다. */
    Map m = {.name = "Echo", .id = 1, .limit = 10, .max = 5};
    Game g = recorded(&m);
    g.round = 2;
    EchoPool pool = {0};
    Action actions[ROUNDS - 1];
    echo_start(&pool, &g);
    echo_actions(&pool, &g, actions);
    in_child(locked_by_parent);
    echo_stop(&pool);
    in_child(locked_by_parent);
    store_unlock();
}

/* 다른 게임이 켜져 있으면 읽기만 되고 저장 파일은 그대로다. */
static void test_blocked_game(void)
{
    Map m = {.name = "Locked", .id = 3, .hash = 7, .limit = 10, .max = 5};
    Game g = recorded(&m);
    Save s = {.stage = 3, .done = 2, .finished = 2, .current = 1}, loaded = {0};
    assert(put_save(&s) && put_replay(&g));
    unsigned char session[256], again[256];
    size_t size = file_bytes("save/session", session, sizeof session);
    struct stat replay, track, st;
    assert(stat("save/stage3.replay", &replay) == 0);
    assert(stat("save/stage3-loop3.rec", &track) == 0);

    int release;
    pid_t other = hold_lock(&release);
    assert(!store_lock() && !store_init());
    assert(load_save(&loaded) == 1 && loaded.done == 2);
    Game copy = {.m = &m};
    assert(get_track(&copy, 0) == 1);

    s.current = 8;
    assert(!put_save(&s) && !put_track(&g, 4) && !put_replay(&g));
    trim(3, 0);
    backup_save();

    /* 새 게임과 되돌리기도 파일을 바꾸지 않는다. */
    memset(&app, 0, sizeof app);
    app.maps[0] = m;
    app.maps[0].id = 1;
    app.maps[2] = m;
    session_start_new();
    assert(!app.storage_ok && app.screen == READY);
    app.g = (Game){.m = &app.maps[2]};
    app.save = s;
    session_rewind_to(0);
    assert(!app.storage_ok && app.screen == PLAY);

    assert(file_bytes("save/session", again, sizeof again) == size);
    assert(memcmp(session, again, size) == 0);
    assert(stat("save/stage3.replay", &st) == 0 && st.st_ino == replay.st_ino);
    assert(stat("save/stage3-loop3.rec", &st) == 0 && st.st_ino == track.st_ino);
    assert(stat("save/stage3-loop5.rec", &st) < 0 && errno == ENOENT);
    assert(stat("save/session.corrupt.3", &st) < 0 && errno == ENOENT);

    /* 상대가 강제 종료되면 커널이 잠금을 풀어 다시 저장할 수 있다. */
    int status;
    assert(kill(other, SIGKILL) == 0 && waitpid(other, &status, 0) == other);
    assert(WIFSIGNALED(status) && close(release) == 0);
    assert(store_lock() && store_init() && put_save(&s));
    assert(load_save(&loaded) == 1 && loaded.current == 8);
    store_unlock();
}

int main(void)
{
    char tmp[] = "/tmp/echo-store-XXXXXX";
    int cwd = open(".", O_RDONLY);
    assert(cwd >= 0 && mkdtemp(tmp) && chdir(tmp) == 0);
    /* 같은 이름의 일반 파일을 저장 폴더로 취급하지 않는다. */
    int fd = open("save", O_WRONLY | O_CREAT | O_EXCL, 0600);
    assert(fd >= 0 && close(fd) == 0);
    assert(!store_init());
    assert(unlink("save") == 0 && store_init() && store_init());
    Save s = {.stage = 1, .done = 3, .current = 2}, loaded = {0};
    assert(load_save(&loaded) == 0);
    assert(put_save(&s) && load_save(&loaded) == 1);
    assert(memcmp(&s, &loaded, sizeof s) == 0);
    struct stat st;
    assert(stat("save/session", &st) == 0 && st.st_size == (off_t)(sizeof s + 4));
    damage("save/session");
    loaded = s;
    assert(load_save(&loaded) == -1 && memcmp(&loaded, &s, sizeof s) == 0);
    backup_save();
    assert(access("save/session", F_OK) < 0 && errno == ENOENT);
    assert(stat("save/session.corrupt.1", &st) == 0);
    fd = open("save/session.corrupt.1", O_WRONLY | O_APPEND);
    assert(fd >= 0 && write(fd, "x", 1) == 1 && close(fd) == 0);
    assert(put_save(&s));

    /* 일부만 쓴 뒤 실패해도 기존 저장 파일과 체크섬은 유지된다. */
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0) {
        struct sigaction action = {0};
        action.sa_handler = SIG_IGN;
        assert(sigemptyset(&action.sa_mask) == 0);
        assert(sigaction(SIGXFSZ, &action, NULL) == 0);
        struct rlimit limit = {8, 8};
        assert(setrlimit(RLIMIT_FSIZE, &limit) == 0);
        Save next = s;
        next.current++;
        int result = put_save(&next);
        assert(close(cwd) == 0);
        _exit(result ? 1 : 0);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    assert(load_save(&loaded) == 1 && loaded.current == s.current);
    damage("save/session");
    backup_save();
    assert(stat("save/session.corrupt.1", &st) == 0);
    assert(st.st_size == (off_t)(sizeof s + 5));
    assert(stat("save/session.corrupt.2", &st) == 0);
    assert(put_save(&s));
    fd = open("save/session", O_WRONLY | O_APPEND);
    assert(fd >= 0 && write(fd, "x", 1) == 1 && close(fd) == 0);
    assert(load_save(&loaded) == -1);
    assert(put_save(&s));
    assert(truncate("save/session", 3) == 0 && load_save(&loaded) == -1);
    assert(put_save(&s));

    Map m = {.name = "Store", .id = 1, .hash = 1234, .limit = 10, .max = 5};
    Game g = recorded(&m), copy = {.m = &m};
    assert(get_track(&copy, 0) == 1 && copy.track[0].n == 10);
    assert(get_track(&copy, 4) == -1);
    Map changed = m;
    changed.hash++;
    copy.m = &changed;
    assert(get_track(&copy, 0) == -2);
    copy.m = &m;
    g.round = 2;
    g.track[2].n = 4;
    assert(put_replay(&g));
    Track last;
    assert(get_replay(&copy, &last) == 1 && copy.round == 2 && last.n == 4);
    damage("save/stage1.replay");
    assert(get_replay(&copy, &last) == -1);

    damage("save/stage1-loop2.rec");
    restore_app(&m);
    assert(app.save.done == 1 && app.g.round == 1 && app.g.track[0].n == 10);
    assert(load_save(&loaded) == 1 && loaded.done == 1);
    assert(get_track(&copy, 1) == -1 && get_track(&copy, 2) == -1);
    g = recorded(&m);
    assert(put_save(&s));
    restore_app(&m);
    session_rewind_to(1);
    restore_app(&m);
    assert(app.save.done == 1 && app.save.current == 3 && app.g.round == 1);
    assert(get_track(&copy, 1) == -1 && get_track(&copy, 2) == -1);

    g = recorded(&m);
    assert(put_save(&s));
    restore_app(&changed);
    assert(app.save.done == 0 && app.g.round == 0);
    assert(load_save(&loaded) == 1 && loaded.done == 0);
    assert(get_track(&copy, 0) == -1);

    g = recorded(&m);
    s.done = 1;
    assert(put_save(&s));
    /* 저장 갱신 직후 중단되어 뒤 기록이 남아 있어도 불러오지 않는다. */
    restore_app(&m);
    assert(app.g.round == 1 && app.g.track[1].n == 0 && app.g.track[2].n == 0);

    /* 저장 실패 후에도 게임 진행을 계속한다. */
    assert(unlink("save/session") == 0 && mkdir("save/session", 0700) == 0);
    app.storage_ok = 1;
    session_rewind_to(0);
    assert(!app.storage_ok && app.screen == PLAY);
    assert(get_track(&copy, 0) == 1);
    assert(rmdir("save/session") == 0);
    test_trim_and_damaged_track();
    test_lock_between_processes();
    test_blocked_game();
    DIR *dir = opendir("save");
    assert(dir);
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        assert(strstr(entry->d_name, ".tmp.") == NULL);
        char path[512];
        snprintf(path, sizeof path, "save/%s", entry->d_name);
        assert(unlink(path) == 0);
    }
    assert(closedir(dir) == 0 && rmdir("save") == 0);
    assert(fchdir(cwd) == 0 && close(cwd) == 0 && rmdir(tmp) == 0);
    puts("PASS: save/record/replay, corruption recovery, rewind and write failure");
    return 0;
}
