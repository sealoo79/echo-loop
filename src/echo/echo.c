#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "echo.h"
#include "clock.h"

#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static int handler(int sig, void (*fn)(int))
{
    struct sigaction sa = {.sa_handler = fn};
    return sigemptyset(&sa.sa_mask) == 0 && sigaction(sig, &sa, NULL) == 0;
}

/* 파이프는 작성자가 하나이고 요청과 응답 모두 PIPE_BUF보다 작다. */
static ssize_t send_bytes(int fd, const void *buf, size_t n)
{
    ssize_t sent;
    do {
        sent = write(fd, buf, n);
    } while (sent < 0 && errno == EINTR);
    return sent;
}

static ssize_t receive(int fd, void *buf, size_t n)
{
    ssize_t got;
    do {
        got = read(fd, buf, n);
    } while (got < 0 && errno == EINTR);
    return got;
}

static void child(const Track *track, int request, int reply)
{
    if (!handler(SIGINT, SIG_IGN) || !handler(SIGWINCH, SIG_IGN) ||
        !handler(SIGTERM, SIG_DFL))
        _exit(1);

    DIR *dir = opendir("/dev/fd");
    if (!dir)
        _exit(1);
    int list = dirfd(dir);
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        char *end;
        long fd = strtol(entry->d_name, &end, 10);
        if (*end == '\0' && fd != list && fd != request && fd != reply)
            close((int)fd);
    }
    closedir(dir);

    int32_t tick;
    while (receive(request, &tick, sizeof tick) == sizeof tick) {
        if (tick < 0 || tick >= TICKS ||
            send_bytes(reply, &track->keys[tick], 1) != 1)
            break;
    }
    _exit(0);
}

static void disconnect(EchoWorker *w)
{
    if (w->request >= 0) {
        close(w->request);
        close(w->reply);
        w->request = w->reply = -1;
    }
}

static int reaped(pid_t pid, int flags)
{
    pid_t result;
    do {
        result = waitpid(pid, NULL, flags);
    } while (result < 0 && errno == EINTR);
    return result == pid || (result < 0 && errno == ECHILD);
}

void echo_stop(EchoPool *pool)
{
    for (int i = 0; i < ROUNDS - 1; i++) {
        EchoWorker *w = &pool->workers[i];
        if (w->pid > 0) {
            kill(w->pid, SIGTERM);
            disconnect(w);
        }
    }
    int64_t deadline = clock_now_ms() + 100;
    for (int i = 0; i < ROUNDS - 1; i++) {
        EchoWorker *w = &pool->workers[i];
        if (w->pid <= 0)
            continue;
        while (!reaped(w->pid, WNOHANG)) {
            if (clock_now_ms() >= deadline) {
                if (kill(w->pid, SIGKILL) == 0 || errno == ESRCH)
                    reaped(w->pid, 0);
                break;
            }
            poll(NULL, 0, 1);
        }
        w->pid = 0;
    }
}

void echo_start(EchoPool *pool, const Game *g)
{
    echo_stop(pool);
    if (!handler(SIGPIPE, SIG_IGN))
        return;
    for (int i = 0; i < g->round; i++) {
        int request[2], reply[2];
        if (pipe(request) < 0)
            continue;
        if (pipe(reply) < 0) {
            close(request[0]);
            close(request[1]);
            continue;
        }
        pid_t pid = fork();
        if (pid == 0)
            child(&g->track[i], request[0], reply[1]);
        close(request[0]);
        close(reply[1]);
        if (pid < 0) {
            close(request[1]);
            close(reply[0]);
            continue;
        }
        pool->workers[i] = (EchoWorker){pid, request[1], reply[0], -1};
    }
}

void echo_actions(EchoPool *pool, const Game *g, Action actions[])
{
    int32_t tick = g->tick;
    struct pollfd fds[ROUNDS - 1];
    int waiting = 0;
    int64_t deadline = clock_now_ms() + 20;
    for (int i = 0; i < g->round; i++) {
        EchoWorker *w = &pool->workers[i];
        actions[i] = g->track[i].keys[tick];
        fds[i] = (struct pollfd){.fd = -1, .events = POLLIN};
        if (w->pid <= 0)
            continue;
        if (w->request < 0) {
            if (reaped(w->pid, WNOHANG))
                w->pid = 0;
            continue;
        }
        if (w->pending_tick < 0) {
            if (send_bytes(w->request, &tick, sizeof tick) != sizeof tick) {
                disconnect(w);
                continue;
            }
            w->pending_tick = tick;
        }
        fds[i].fd = w->reply;
        waiting++;
    }
    while (waiting) {
        int ms = (int)(deadline - clock_now_ms());
        if (ms <= 0)
            break;
        int ready = poll(fds, g->round, ms);
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready <= 0)
            break;
        for (int i = 0; i < g->round; i++) {
            if (!fds[i].revents)
                continue;
            EchoWorker *w = &pool->workers[i];
            Action key;
            if ((fds[i].revents & POLLIN) && receive(w->reply, &key, 1) == 1) {
                /* 시간 초과 뒤에 도착한 이전 틱 응답은 버린다. */
                if (w->pending_tick == tick)
                    actions[i] = key;
                w->pending_tick = -1;
            } else {
                disconnect(w);
            }
            fds[i].fd = -1;
            waiting--;
        }
    }
}
