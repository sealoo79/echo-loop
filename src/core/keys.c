#include "keys.h"

#include <string.h>

/* 키마다 누른 순서를 적는다. 0이면 누르지 않은 상태 */
static unsigned long held[128], press_order;

static int known(int key)
{
    return key >= 0 && key < 128;
}

void keys_down(int key)
{
    if (known(key))
        held[key] = ++press_order;
}

void keys_up(int key)
{
    if (known(key))
        held[key] = 0;
}

void keys_clear(void)
{
    memset(held, 0, sizeof held);
}

char keys_action(void)
{
    unsigned long best = 0;
    char result = '.';
    for (int i = 0; i < 128; i++) {
        if (held[i] > best) {
            best = held[i];
            result = (char)i;
        }
    }
    return result;
}
