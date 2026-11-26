#define _POSIX_C_SOURCE 200809L
#include "store.h"
#include "sim.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* 저장 폴더 잠금. 잠금은 프로세스 단위라 잡은 프로세스를 함께 기억한다. */
static int lock_fd = -1;
static pid_t lock_owner;
static int locked_out;      /* 다른 게임이 잠금을 가지고 있어 쓰지 않는다 */

static uint32_t checksum(const void *v, size_t n)
{
    const unsigned char *p = v;
    uint32_t h = 2166136261u;
    while (n--) h = (h ^ *p++) * 16777619u;
    return h;
}

static int open_file(const char *path, int flags)
{
    int fd;
    do { fd = open(path, flags, 0600); } while (fd < 0 && errno == EINTR);
    return fd;
}

static int sync_file(int fd)
{
    int result;
    do { result = fsync(fd); } while (result < 0 && errno == EINTR);
    return result == 0;
}

static int remove_file(const char *path)
{
    int result;
    do { result = unlink(path); } while (result < 0 && errno == EINTR);
    if (result < 0 && errno != ENOENT) {
        perror(path);
        return 0;
    }
    return 1;
}

static int write_all(int fd, const void *data, size_t n)
{
    const unsigned char *p = data;
    while (n) {
        ssize_t count = write(fd, p, n);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return 0;
        p += count;
        n -= (size_t)count;
    }
    return 1;
}

static int read_all(int fd, void *data, size_t n)
{
    unsigned char *p = data;
    while (n) {
        ssize_t count = read(fd, p, n);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return 0;
        p += count;
        n -= (size_t)count;
    }
    return 1;
}

/* 임시 파일의 내용과 디렉터리 변경을 각각 동기화한다. */
static int write_blob(const char *path, const void *data, size_t n)
{
    static unsigned int serial;
    char tmp[160];
    int fd = -1;
    if (locked_out) return 0;
    for (int attempt = 0; attempt < 1000; attempt++) {
        snprintf(tmp, sizeof tmp, "%s.tmp.%ld.%u", path, (long)getpid(), serial++);
        fd = open_file(tmp, O_WRONLY | O_CREAT | O_EXCL);
        if (fd >= 0 || errno != EEXIST) break;
    }
    if (fd < 0) return 0;
    uint32_t h = checksum(data, n);
    int ok = write_all(fd, &h, sizeof h) && write_all(fd, data, n) && sync_file(fd);
    /* close 실패 시 같은 fd 번호를 재사용해서 닫지 않는다. */
    if (close(fd) < 0) ok = 0;
    if (ok) {
        int result;
        do { result = rename(tmp, path); } while (result < 0 && errno == EINTR);
        ok = result == 0;
    }
    if (!ok) {
        if (!remove_file(tmp)) return 0;
        return 0;
    }
    int dir = open_file("save", O_RDONLY);
    if (dir < 0) return 0;
    ok = sync_file(dir);
    if (close(dir) < 0) ok = 0;
    return ok;
}

/* 1 성공, 0 파일 없음, -1 손상 또는 입출력 오류. */
static int read_blob(const char *path, void *data, size_t n)
{
    int fd = open_file(path, O_RDONLY);
    if (fd < 0) return errno == ENOENT ? 0 : -1;
    uint32_t h;
    int ok = read_all(fd, &h, sizeof h) && read_all(fd, data, n);
    if (ok) {
        unsigned char extra;
        ssize_t count;
        do { count = read(fd, &extra, 1); } while (count < 0 && errno == EINTR);
        ok = count == 0 && h == checksum(data, n);
    }
    if (close(fd) < 0) ok = 0;
    return ok ? 1 : -1;
}

void store_unlock(void)
{
    /* close 하면 커널이 잠금을 푼다. 실패해도 같은 번호를 다시 닫지 않는다. */
    if (lock_fd >= 0 && close(lock_fd) < 0) perror("save/lock");
    lock_fd = -1;
    locked_out = 0;
}

int store_lock(void)
{
    static int registered;
    /* 같은 파일을 다시 열었다 닫으면 잠금이 풀리므로 새로 열지 않는다. */
    if (lock_fd >= 0 && lock_owner == getpid()) return 1;
    store_unlock();     /* fork로 물려받은 디스크립터는 이 프로세스의 잠금이 아니다 */

    int fd = open_file("save/lock", O_RDWR | O_CREAT);
    if (fd < 0) {
        perror("save/lock");
        return 1;
    }
    struct flock region = {.l_type = F_WRLCK, .l_whence = SEEK_SET};
    int result = fcntl(fd, F_SETFD, FD_CLOEXEC);
    if (result == 0)
        do { result = fcntl(fd, F_SETLK, &region); } while (result < 0 && errno == EINTR);
    if (result == 0) {
        lock_fd = fd;
        lock_owner = getpid();
        if (!registered && atexit(store_unlock) == 0) registered = 1;
        return 1;
    }
    locked_out = errno == EACCES || errno == EAGAIN;
    /* 잠금을 지원하지 않는 파일 시스템에서는 지금처럼 저장한다. */
    if (!locked_out) perror("save/lock");
    if (close(fd) < 0) perror("save/lock");
    return !locked_out;
}

int store_init(void)
{
    int result;
    if (locked_out) return 0;
    do { result = mkdir("save", 0700); } while (result < 0 && errno == EINTR);
    if (result == 0) return 1;
    if (errno != EEXIST) return 0;
    struct stat st;
    do { result = stat("save", &st); } while (result < 0 && errno == EINTR);
    return result == 0 && S_ISDIR(st.st_mode);
}

int load_save(Save *s)
{
    Save loaded;
    int v = read_blob("save/session", &loaded, sizeof loaded);
    if (v != 1) return v;
    if (loaded.stage < 1 || loaded.stage > LEVELS || loaded.done < 0 || loaded.done > ROUNDS ||
        loaded.finished < 0 || loaded.finished > LEVELS || loaded.current < 0 ||
        loaded.stage > loaded.finished + 1) return -1;
    for (int i = 0; i < LEVELS; i++)
        if (loaded.rewinds[i] < 0) return -1;
    *s = loaded;
    return 1;
}

int put_save(const Save *s)
{
    return write_blob("save/session", s, sizeof *s);
}

/* link의 EEXIST로 기존 백업을 보호하고, 보관 성공 뒤 원본을 지운다. */
void backup_save(void)
{
    char path[100];
    if (locked_out) return;
    for (int i = 1; i < 100000; i++) {
        snprintf(path, sizeof path, "save/session.corrupt.%d", i);
        int result;
        do { result = link("save/session", path); } while (result < 0 && errno == EINTR);
        if (result == 0) {
            if (!remove_file("save/session")) return;
            return;
        }
        if (errno == EEXIST) continue;
        if (errno != ENOENT) perror("save/session");
        return;
    }
    fprintf(stderr, "save/session: 백업 파일 번호를 모두 사용함\n");
}

typedef struct {
    char name[48];
    uint32_t hash;
    int id, count;
    Track tracks[ROUNDS];
} Archive;

/* r < 0 이면 리플레이 파일, 아니면 (r+1)회차 기록 파일 */
static void path_for(char *p, int id, int r)
{
    if (r < 0)
        sprintf(p, "save/stage%d.replay", id);
    else
        sprintf(p, "save/stage%d-loop%d.rec", id, r + 1);
}

static int valid(const Track *t, int max, int full)
{
    if (t->n < 1 || t->n > max || (full && t->n != max))
        return 0;
    for (int j = 0; j < t->n; j++)
        if (!is_action(t->keys[j]))
            return 0;
    return 1;
}

static int record(const Game *g, int r, int archive)
{
    Archive a = {0};
    strcpy(a.name, g->m->name);
    a.id = g->m->id;
    a.hash = g->m->hash;
    a.count = archive ? r + 1 : 1;
    for (int i = 0; i < a.count; i++)
        a.tracks[i] = g->track[archive ? i : r];
    char p[80];
    path_for(p, a.id, archive ? -1 : r);
    return write_blob(p, &a, sizeof a);
}

int put_track(const Game *g, int r)
{
    return record(g, r, 0);
}

int put_replay(const Game *g)
{
    return record(g, g->round, 1);
}

/* 1 성공, -1 손상, -2 맵이 바뀜 */
static int fetch(Game *g, int r, Track *last)
{
    Archive a;
    char p[80];
    path_for(p, g->m->id, r);
    if (read_blob(p, &a, sizeof a) != 1)
        return -1;
    if (a.hash != g->m->hash || memcmp(a.name, g->m->name, 48) || a.id != g->m->id)
        return -2;
    if (a.count < 1 || a.count > g->m->max || (r >= 0 && a.count != 1))
        return -1;
    for (int i = 0; i < a.count; i++)
        if (!valid(&a.tracks[i], g->m->limit, r >= 0 || i < a.count - 1))
            return -1;
    if (r >= 0) {
        g->track[r] = a.tracks[0];
    } else {
        reset_loop(g, a.count - 1);
        for (int i = 0; i < a.count - 1; i++)
            g->track[i] = a.tracks[i];
        *last = a.tracks[a.count - 1];
    }
    return 1;
}

int get_track(Game *g, int r)
{
    return fetch(g, r, NULL);
}

int get_replay(Game *g, Track *t)
{
    return fetch(g, -1, t);
}

/* from 회차부터 뒤의 기록 파일 삭제 */
void trim(int id, int from)
{
    char p[80];
    if (locked_out) return;
    for (int r = from; r < ROUNDS; r++) {
        path_for(p, id, r);
        if (!remove_file(p)) return;
    }
}
