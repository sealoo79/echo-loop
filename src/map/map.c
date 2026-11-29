#define _POSIX_C_SOURCE 200809L
#include "map.h"
#include "map_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    int fd, line;
    const char *path;
    unsigned char bytes[1024];
    size_t pos, size;
    uint32_t hash;
} Reader;

static int error_at(const Reader *r, int line, const char *format, ...)
{
    va_list args;
    fprintf(stderr, "%s:%d: ", r->path, line);
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    return 0;
}

/* 개행도 해시에 포함한다. EOF 0, 한 줄 1, 읽기/형식 오류 -1. */
static int next_line(Reader *r, char line[256])
{
    size_t n = 0;
    r->line++;
    for (;;) {
        if (r->pos == r->size) {
            ssize_t count;
            do {
                count = read(r->fd, r->bytes, sizeof r->bytes);
            } while (count < 0 && errno == EINTR);
            if (count < 0) {
                error_at(r, r->line, "파일 읽기 실패: %s", strerror(errno));
                return -1;
            }
            if (!count) {
                if (!n) return 0;
                break;
            }
            r->size = (size_t)count;
            r->pos = 0;
        }
        unsigned char c = r->bytes[r->pos++];
        r->hash = (r->hash ^ c) * 16777619u;
        if (!c) {
            error_at(r, r->line, "NUL 문자는 허용되지 않음");
            return -1;
        }
        if (c == '\n') break;
        if (n == 255) {
            error_at(r, r->line, "한 줄은 255바이트를 넘을 수 없음");
            return -1;
        }
        line[n++] = (char)c;
    }
    if (n && line[n - 1] == '\r') n--;
    line[n] = 0;
    return 1;
}

static int number(const char *s, int min, int max, int *out)
{
    if (*s < '0' || *s > '9') return 0;
    char *end;
    errno = 0;
    long n = strtol(s, &end, 10);
    if (errno || *end || n < min || n > max) return 0;
    *out = (int)n;
    return 1;
}

static int fields(char *line, char *parts[5])
{
    int n = 0;
    char *state;
    for (char *p = strtok_r(line, " \t\r\v\f", &state); p;
         p = strtok_r(NULL, " \t\r\v\f", &state)) {
        if (n == 5) return n;
        parts[n++] = p;
    }
    return n;
}

static int parse(Reader *r, Map *m)
{
    char line[256], *parts[5];
    int got = next_line(r, line);
    if (got < 0) return 0;
    if (!got) return error_at(r, 1, "맵 헤더가 없음");
    if (fields(line, parts) != 4 || strlen(parts[0]) >= sizeof m->name)
        return error_at(r, 1, "헤더 형식은 이름 제한틱 최대회차 발판수");
    strcpy(m->name, parts[0]);
    if (!number(parts[1], 1, TICKS, &m->limit))
        return error_at(r, 1, "제한 틱은 1~250이어야 함");
    if (!number(parts[2], 2, ROUNDS, &m->max))
        return error_at(r, 1, "최대 회차는 2~5이어야 함");
    if (!number(parts[3], 1, PLATES, &m->np))
        return error_at(r, 1, "발판 수는 1~6이어야 함");
    int linked[PLATES] = {0};
    for (int p = 0; p < m->np; p++) {
        got = next_line(r, line);
        if (got < 0) return 0;
        if (!got) return error_at(r, r->line, "발판 %c의 설정이 없음", 'a' + p);
        if (fields(line, parts) != 2)
            return error_at(r, r->line, "발판 형식은 필요틱 연결문");
        if (!number(parts[0], 1, 1, &m->required[p]))
            return error_at(r, r->line, "발판 필요 틱은 1이어야 함");
        if (strlen(parts[1]) != 1 || parts[1][0] < 'A' || parts[1][0] > 'F')
            return error_at(r, r->line, "연결 문은 A~F이어야 함");
        m->gate[p] = parts[1][0] - 'A';
        linked[m->gate[p]]++;
    }
    int starts = 0, goals = 0;
    int pads[PLATES] = {0}, doors[PLATES] = {0};
    int first = m->np + 2;
    while ((got = next_line(r, line)) > 0) {
        int w = (int)strlen(line), y = m->h;
        if (w < 1 || w > 60 || y >= 18)
            return error_at(r, r->line, "지도 크기는 최대 60x18이어야 함");
        if (y && w != m->w)
            return error_at(r, r->line, "지도는 직사각형이어야 함");
        m->w = w;
        for (int x = 0; x < w; x++) {
            char tile = line[x];
            if ((!x || x == w - 1 || !y) && tile != '#')
                return error_at(r, r->line, "바깥 테두리는 벽이어야 함");
            Pos pos = {x, y};
            if (tile == '@') {
                if (starts++) return error_at(r, r->line, "시작 위치 @가 중복됨");
                m->start = pos;
                tile = '.';
            } else if (tile >= '2' && tile <= '0' + ROUNDS) {
                int k = tile - '1';
                if (k >= m->max)
                    return error_at(r, r->line, "%c회차 시작 위치가 최대 회차보다 큼", tile);
                /* 테두리는 벽이라 x가 0인 시작 위치는 없다. */
                if (m->round_start[k].x)
                    return error_at(r, r->line, "%c회차 시작 위치가 중복됨", tile);
                m->round_start[k] = pos;
                tile = '.';
            } else if (tile == '&') {
                if (m->generator.x) return error_at(r, r->line, "발전소가 중복됨");
                m->generator = pos;
            } else if (tile == '*') {
                if (m->nb == BOXES) return error_at(r, r->line, "상자 *는 최대 %d개", BOXES);
                m->box[m->nb++] = pos;
                tile = '.';
            } else if (tile == '!') {
                if (goals++) return error_at(r, r->line, "출구 !가 중복됨");
                m->goal = pos;
            } else if (tile >= 'a' && tile < 'a' + m->np) {
                int p = tile - 'a';
                if (pads[p]++) return error_at(r, r->line, "발판 %c가 중복됨", tile);
                m->plate[p] = pos;
            } else if (tile >= 'A' && tile <= 'F') {
                int d = tile - 'A';
                if (doors[d]) return error_at(r, r->line, "문 %c가 중복됨", tile);
                doors[d] = r->line;
            } else if (tile != '.' && tile != '#') {
                return error_at(r, r->line, "허용되지 않은 지도 문자 '%c'", tile);
            }
            m->tile[y][x] = tile;
        }
        m->h++;
    }
    if (got < 0) return 0;
    if (!m->h) return error_at(r, first, "지도 행이 없음");
    for (int x = 0; x < m->w; x++)
        if (m->tile[m->h - 1][x] != '#')
            return error_at(r, first + m->h - 1, "바깥 테두리는 벽이어야 함");
    if (!starts) return error_at(r, first, "시작 위치 @가 없음");
    if (!goals) return error_at(r, first, "출구 !가 없음");
    for (int p = 0; p < m->np; p++) {
        if (!pads[p]) return error_at(r, p + 2, "발판 %c가 지도에 없음", 'a' + p);
        if (!doors[m->gate[p]])
            return error_at(r, p + 2, "발판 %c에 연결된 문 %c가 지도에 없음",
                            'a' + p, 'A' + m->gate[p]);
    }
    for (int d = 0; d < PLATES; d++)
        if (doors[d] && !linked[d])
            return error_at(r, doors[d], "문 %c에 연결된 발판이 없음", 'A' + d);
    m->hash = r->hash;
    return 1;
}

int map_read_file(Map *m, const char *path, int id)
{
    Reader r = {.path = path, .hash = 2166136261u};
    do {
        r.fd = open(path, O_RDONLY);
    } while (r.fd < 0 && errno == EINTR);
    if (r.fd < 0) return error_at(&r, 1, "파일 열기 실패: %s", strerror(errno));
    Map parsed = {.id = id};
    int ok = parse(&r, &parsed);
    /* close 실패 후에는 같은 번호의 fd를 다시 닫지 않는다. */
    if (close(r.fd) < 0) {
        error_at(&r, r.line ? r.line : 1, "파일 닫기 실패: %s", strerror(errno));
        return 0;
    }
    if (ok) *m = parsed;
    return ok;
}

int read_map(Map *m, int id)
{
    char path[80];
    snprintf(path, sizeof path, "maps/%d.map", id);
    return map_read_file(m, path, id);
}
