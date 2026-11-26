#define _POSIX_C_SOURCE 200809L
#include "input.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/*
 * 확장 키보드 프로토콜을 지원하는 터미널은 키 누름·반복·뗌을 따로 보내 준다.
 * 지원하지 않는 터미널은 일반 문자와 운영체제 키 반복이 그대로 들어온다.
 */
static unsigned long held[128], press_order;

void input_setup_events(void)
{
    const char *keys = "wasdqezcktyn12345";
    for (const char *p = keys; *p; p++) {
        for (int event = 1; event <= 3; event++) {
            int ch = (unsigned char)*p;
            char seq[40];
            int code = EVENT_BASE + 3 * ch + event - 1;
            snprintf(seq, sizeof seq, "\033[%d;1:%du", ch, event);
            define_key(seq, code);
            if (event == 1) {
                snprintf(seq, sizeof seq, "\033[%du", ch);
                define_key(seq, code);
            }
        }
    }
    /* Enter(13), Esc(27) */
    for (int i = 0; i < 2; i++) {
        int ch = i ? 27 : 13;
        char seq[30];
        for (int e = 1; e <= 3; e++) {
            snprintf(seq, sizeof seq, "\033[%d;1:%du", ch, e);
            define_key(seq, EVENT_BASE + 3 * ch + e - 1);
        }
        snprintf(seq, sizeof seq, "\033[%du", ch);
        define_key(seq, EVENT_BASE + 3 * ch);
    }
    fputs("\033[>11u", stdout);
    fflush(stdout);
}

int input_wait(int timeout_ms)
{
    struct pollfd p = {.fd = STDIN_FILENO, .events = POLLIN};
    if (timeout_ms < 0)
        timeout_ms = 0;
    int n = poll(&p, 1, timeout_ms);
    if (n < 0)
        return errno == EINTR ? -1 : 0;
    return n > 0;
}

void input_restore_keyboard(void)
{
    fputs("\033[<u", stdout);
    fflush(stdout);
}

char input_held_action(void)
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

void input_hold(int action)
{
    held[action] = ++press_order;
}

void input_release(int action)
{
    held[action] = 0;
}

void input_clear_held(void)
{
    memset(held, 0, sizeof held);
}
