#include "map.h"

#include <stdio.h>
#include <string.h>

/*
 * 맵 파일 형식
 *   1줄: 이름 제한틱 최대회차 발판수
 *   발판 수만큼: 필요틱 연결된문(A~F)
 *   나머지: 지도 (# 벽, . 바닥, @ 시작, ! 출구, a~f 발판, A~F 문)
 */
int read_map(Map *m, int id)
{
    char path[80], line[256];
    int ln = 0, starts = 0, goals = 0;
    int doors[PLATES] = {0}, pads[PLATES] = {0};

    snprintf(path, sizeof path, "maps/%d.map", id);
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        return 0;
    }
    memset(m, 0, sizeof *m);
    m->id = id;
    m->hash = 2166136261u;

    while (fgets(line, sizeof line, f)) {
        ln++;
        for (unsigned char *p = (unsigned char *)line; *p; p++)
            m->hash = (m->hash ^ *p) * 16777619u;
        line[strcspn(line, "\r\n")] = 0;

        if (ln == 1) {
            if (sscanf(line, "%47s %d %d %d", m->name, &m->limit, &m->max, &m->np) != 4 ||
                m->limit < 1 || m->limit > TICKS || m->max < 1 || m->max > ROUNDS ||
                m->np < 1 || m->np > PLATES)
                goto invalid;
            continue;
        }

        if (ln <= 1 + m->np) {
            int i = ln - 2;
            char door;
            if (sscanf(line, "%d %c", &m->required[i], &door) != 2 ||
                m->required[i] < 1 || m->required[i] > m->limit ||
                door < 'A' || door >= 'A' + PLATES)
                goto invalid;
            m->gate[i] = door - 'A';
            continue;
        }

        int y = m->h, w = (int)strlen(line);
        if (!y)
            m->w = w;
        if (y >= 18 || w != m->w || w < 1 || w > 60)
            goto invalid;
        for (int x = 0; x < w; x++) {
            char c = line[x];
            Pos p = {x, y};
            if (c == '@') {
                m->start = p;
                starts++;
                c = '.';
            } else if (c == '!') {
                m->goal = p;
                goals++;
            } else if (c >= 'a' && c < 'a' + m->np) {
                m->plate[c - 'a'] = p;
                pads[c - 'a']++;
            } else if (c >= 'A' && c < 'A' + PLATES) {
                doors[c - 'A']++;
            } else if (c != '#' && c != '.') {
                goto invalid;
            }
            m->tile[y][x] = c;
        }
        m->h++;
    }

    if (starts != 1 || goals != 1)
        goto invalid;
    for (int i = 0; i < m->np; i++)
        if (pads[i] != 1 || doors[m->gate[i]] != 1)
            goto invalid;
    fclose(f);
    return 1;

invalid:
    fprintf(stderr, "%s:%d: invalid map\n", path, ln);
    fclose(f);
    return 0;
}
