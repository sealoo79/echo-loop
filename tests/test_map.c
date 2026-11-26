#define _POSIX_C_SOURCE 200809L
#include "map.h"
#include "../src/map/map_internal.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char valid[] = "Test 150 2 1\n1 A\n#######\n#@aA.!#\n#######\n";

static void check(const char *data, size_t size, const char *error)
{
    char path[] = "/tmp/echo-map-XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0);
    FILE *file = fdopen(fd, "wb");
    assert(file && fwrite(data, 1, size, file) == size && fclose(file) == 0);
    FILE *capture = tmpfile();
    assert(capture && fflush(stderr) == 0);
    int saved = dup(STDERR_FILENO);
    assert(saved >= 0 && dup2(fileno(capture), STDERR_FILENO) >= 0);
    Map m, before;
    memset(&m, 0x5a, sizeof m);
    memcpy(&before, &m, sizeof m);
    int result = map_read_file(&m, path, 7);
    assert(fflush(stderr) == 0 && dup2(saved, STDERR_FILENO) >= 0);
    assert(close(saved) == 0);
    rewind(capture);
    char actual[512] = {0}, expected[512];
    size_t n = fread(actual, 1, sizeof actual - 1, capture);
    assert(!ferror(capture) && n < sizeof actual - 1 && fclose(capture) == 0);
    if (error) {
        assert(!result && memcmp(&m, &before, sizeof m) == 0);
        snprintf(expected, sizeof expected, "%s:%s\n", path, error);
        if (strcmp(actual, expected)) fprintf(stderr, "expected %sactual %s", expected, actual);
        assert(strcmp(actual, expected) == 0);
    } else {
        uint32_t hash = 2166136261u;
        for (size_t i = 0; i < size; i++) hash = (hash ^ (unsigned char)data[i]) * 16777619u;
        assert(result && !actual[0] && m.id == 7 && m.hash == hash);
        assert(m.start.x == 1 && m.start.y == 1 && m.goal.x == 5);
    }
    assert(unlink(path) == 0);
}

int main(void)
{
    Map m;
    for (int id = 1; id <= LEVELS; id++) assert(read_map(&m, id));
    check(valid, strlen(valid), NULL);
    check(valid, strlen(valid) - 1, NULL);
    const char crlf[] = "Test 150 2 1\r\n1 A\r\n#######\r\n#@aA.!#\r\n#######\r\n";
    check(crlf, strlen(crlf), NULL);
    struct { const char *text, *error; } cases[] = {
        {"", "1: 맵 헤더가 없음"},
        {"Test 150 2 1 extra\n", "1: 헤더 형식은 이름 제한틱 최대회차 발판수"},
        {"Test 99999999999999999999999999 2 1\n", "1: 제한 틱은 1~250이어야 함"},
        {"Test 0 2 1\n", "1: 제한 틱은 1~250이어야 함"},
        {"Test 251 2 1\n", "1: 제한 틱은 1~250이어야 함"},
        {"Test 150 1 1\n", "1: 최대 회차는 2~5이어야 함"},
        {"Test 150 6 1\n", "1: 최대 회차는 2~5이어야 함"},
        {"Test 150 2 7\n", "1: 발판 수는 1~6이어야 함"},
        {"Test 150 2 1\n", "2: 발판 a의 설정이 없음"},
        {"Test 150 2 1\n2 A\n", "2: 발판 필요 틱은 1이어야 함"},
        {"Test 150 2 1\n1 G\n", "2: 연결 문은 A~F이어야 함"},
        {"Test 150 2 1\n1 A extra\n", "2: 발판 형식은 필요틱 연결문"},
        {"Test 150 2 1\n1 A\n", "3: 지도 행이 없음"},
        {"Test 150 2 1\n1 A\n#######\n#@aA.!##\n", "4: 지도는 직사각형이어야 함"},
        {"Test 150 2 1\n1 A\n#######\n#@aA.!#\n######.\n", "5: 바깥 테두리는 벽이어야 함"},
        {"Test 150 2 1\n1 A\n#######\n#@a?.!#\n", "4: 허용되지 않은 지도 문자 '?'"},
        {"Test 150 2 1\n1 A\n#######\n#@aA@!#\n", "4: 시작 위치 @가 중복됨"},
        {"Test 150 2 1\n1 A\n#######\n#@aA!!#\n", "4: 출구 !가 중복됨"},
        {"Test 150 2 1\n1 A\n#######\n#@aa.!#\n", "4: 발판 a가 중복됨"},
        {"Test 150 2 1\n1 A\n#######\n#@AA.!#\n", "4: 문 A가 중복됨"},
        {"Test 150 2 1\n1 A\n#######\n#.aA.!#\n#######\n", "3: 시작 위치 @가 없음"},
        {"Test 150 2 1\n1 A\n#######\n#@aA..#\n#######\n", "3: 출구 !가 없음"},
        {"Test 150 2 1\n1 A\n#######\n#@.A.!#\n#######\n", "2: 발판 a가 지도에 없음"},
        {"Test 150 2 1\n1 B\n#######\n#@aA.!#\n#######\n", "2: 발판 a에 연결된 문 B가 지도에 없음"},
        {"Test 150 2 1\n1 A\n########\n#@aAB.!#\n########\n", "4: 문 B에 연결된 발판이 없음"}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++)
        check(cases[i].text, strlen(cases[i].text), cases[i].error);
    char nul[] = "Test 150 2 1\n1 A\n#######\n#@aA.!#\n#######\n";
    nul[25] = '\0';
    check(nul, sizeof nul - 1, "4: NUL 문자는 허용되지 않음");
    char large[2048];
    size_t used = (size_t)sprintf(large, "Test 250 5 1\n1 A\n");
    for (int y = 0; y < 18; y++) {
        for (int x = 0; x < 60; x++)
            large[used++] = (!x || x == 59 || !y || y == 17) ? '#' : '.';
        large[used++] = '\n';
    }
    size_t row = strlen("Test 250 5 1\n1 A\n") + 61;
    memcpy(large + row + 1, "@aA.!", 5);
    check(large, used, NULL);
    memset(large + used, '#', 60);
    large[used + 60] = '\n';
    check(large, used + 61, "21: 지도 크기는 최대 60x18이어야 함");
    used = (size_t)sprintf(large, "Test 150 2 1\n1 A\n");
    memset(large + used, '#', 61);
    large[used + 61] = '\n';
    check(large, used + 62, "3: 지도 크기는 최대 60x18이어야 함");
    memset(large, 'x', 256);
    check(large, 256, "1: 한 줄은 255바이트를 넘을 수 없음");
    struct { const char *name, *error; } fixtures[] = {
        {"missing_gate", "2: 발판 a에 연결된 문 B가 지도에 없음"},
        {"open_border", "5: 바깥 테두리는 벽이어야 함"},
        {"ragged", "4: 지도는 직사각형이어야 함"},
        {"shared_gate", NULL}
    };
    for (size_t i = 0; i < sizeof fixtures / sizeof fixtures[0]; i++) {
        char path[128];
        snprintf(path, sizeof path, "tests/fixtures/maps/%s.map", fixtures[i].name);
        FILE *f = fopen(path, "rb");
        assert(f);
        size_t n = fread(large, 1, sizeof large, f);
        assert(n < sizeof large && !ferror(f) && fclose(f) == 0);
        check(large, n, fixtures[i].error);
    }
    puts("PASS: map validation, diagnostics and byte hashes");
    return 0;
}
