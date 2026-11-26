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

/* 파일 앞에 붙이는 FNV-1a 체크섬 */
static uint32_t checksum(const void *v, size_t n)
{
    const unsigned char *p = v;
    uint32_t h = 2166136261u;
    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}

/* 임시 파일에 쓰고 fsync 후 rename. 저장 중에 꺼져도 이전 파일이 남는다. */
static int write_blob(const char *path, const void *data, size_t n)
{
    char tmp[160];
    snprintf(tmp, sizeof tmp, "%s.XXXXXX", path);
    int fd = mkstemp(tmp);
    if (fd < 0)
        return 0;
    FILE *f = fdopen(fd, "wb");
    if (!f) {
        close(fd);
        unlink(tmp);
        return 0;
    }
    uint32_t h = checksum(data, n);
    int ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(data, n, 1, f) == 1 &&
             fflush(f) == 0 && fsync(fd) == 0;
    if (fclose(f))
        ok = 0;
    if (ok && rename(tmp, path) == 0) {
        int d = open("save", O_RDONLY);
        if (d >= 0) {
            fsync(d);
            close(d);
        }
        return 1;
    }
    unlink(tmp);
    return 0;
}

/* 1 성공, 0 파일 없음, -1 손상 */
static int read_blob(const char *path, void *data, size_t n)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return errno == ENOENT ? 0 : -1;
    uint32_t h;
    int ok = fread(&h, sizeof h, 1, f) == 1 && fread(data, n, 1, f) == 1 &&
             fgetc(f) == EOF && h == checksum(data, n);
    fclose(f);
    return ok ? 1 : -1;
}

int store_init(void)
{
    return mkdir("save", 0700) == 0 || errno == EEXIST;
}

int load_save(Save *s)
{
    int v = read_blob("save/session", s, sizeof *s);
    if (v != 1)
        return v;
    if (s->stage < 1 || s->stage > 5 || s->done < 0 || s->done > 5 ||
        s->finished < 0 || s->finished > 5 || s->current < 0 ||
        s->stage > s->finished + 1)
        return -1;
    for (int i = 0; i < 5; i++)
        if (s->rewinds[i] < 0)
            return -1;
    return 1;
}

int put_save(const Save *s)
{
    return write_blob("save/session", s, sizeof *s);
}

/* 손상된 저장 파일은 지우지 않고 session.corrupt.N 으로 보관 */
void backup_save(void)
{
    char p[100];
    for (int i = 1; i < 100000; i++) {
        snprintf(p, sizeof p, "save/session.corrupt.%d", i);
        if (access(p, F_OK) != 0) {
            rename("save/session", p);
            return;
        }
    }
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
    for (int r = from; r < ROUNDS; r++) {
        path_for(p, id, r);
        unlink(p);
    }
}
