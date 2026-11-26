#define _DARWIN_C_SOURCE

#define _POSIX_C_SOURCE 200809L
#include "store.h"
#include "app.h"
#include "session.h"
#include "sim.h"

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
