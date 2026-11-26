#include "../src/map/map_internal.h"

#include <glob.h>
#include <stdio.h>

static int validate(const char *path)
{
    Map m;
    if (!map_read_file(&m, path, 0)) return 0;
    printf("%s: OK (%dx%d, %u)\n", path, m.w, m.h, (unsigned)m.hash);
    return 1;
}

int main(int argc, char **argv)
{
    int ok = 1;
    if (argc > 1) {
        for (int i = 1; i < argc; i++)
            if (!validate(argv[i])) ok = 0;
    } else {
        glob_t paths = {0};
        int result = glob("maps/*.map", GLOB_ERR, NULL, &paths);
        if (result) {
            fprintf(stderr, "maps/*.map: 검사할 맵 목록을 읽을 수 없음\n");
            globfree(&paths);
            return 1;
        }
        for (size_t i = 0; i < paths.gl_pathc; i++)
            if (!validate(paths.gl_pathv[i])) ok = 0;
        globfree(&paths);
    }
    return ok ? 0 : 1;
}
