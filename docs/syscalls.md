# 시스템 콜 정리

Echo Loop의 `src/`에서 직접 호출하는 시스템 콜은 **21종**입니다. 위치는 `파일` · `함수` 순서이며 경로는 `src/` 기준입니다.

## 프로세스

| 시스템 콜 | 위치 | 이유 |
|---|---|---|
| `fork` | `echo/echo.c` · `echo_start` | 지난 회차 하나마다 Echo 자식 프로세스를 하나 만든다 |
| `waitpid` | `echo/echo.c` · `reaped` | 끝난 자식을 회수해 좀비를 남기지 않는다. `WNOHANG`으로 게임을 멈추지 않고 확인한다 |
| `kill` | `echo/echo.c` · `echo_stop` | 회차 종료·되돌리기·게임 종료 때 `SIGTERM`, 100ms 안에 끝나지 않으면 `SIGKILL` |
| `_exit` | `echo/echo.c` · `child` | 자식이 부모의 `atexit` 정리(화면 복구, 잠금 해제)를 실행하지 않고 끝난다 |
| `getpid` | `store/store.c` · `write_blob`, `store_lock` | 임시 파일 이름을 겹치지 않게 만들고, 저장 잠금을 잡은 프로세스를 구분한다 |

## 프로세스 간 통신 · 대기

| 시스템 콜 | 위치 | 이유 |
|---|---|---|
| `pipe` | `echo/echo.c` · `echo_start` | Echo마다 요청(틱 번호)과 응답(행동 1바이트) 파이프를 하나씩 만든다 |
| `poll` | `core/input.c` · `input_wait` | 다음 틱까지만 키 입력을 기다린다 |
| | `echo/echo.c` · `echo_actions` | 여러 Echo의 응답을 한 번에 최대 20ms 기다린다 |
| | `echo/echo.c` · `echo_stop` | 자식이 끝나기를 기다리는 동안 1ms씩 쉰다 |

## 파일

| 시스템 콜 | 위치 | 이유 |
|---|---|---|
| `open` | `map/map.c` · `map_read_file` | 맵 파일 읽기 |
| | `store/store.c` · `open_file` | 저장·기록·잠금 파일과 저장 폴더 열기. 임시 파일은 `O_EXCL`로 새로 만든다 |
| `read` | `map/map.c` · `next_line` | 맵을 블록 단위로 읽어 줄로 나눈다 |
| | `store/store.c` · `read_all`, `read_blob` | 저장 내용을 끝까지 읽고, 남는 데이터가 없는지 확인한다 |
| | `echo/echo.c` · `receive` | 파이프에서 틱 번호·행동을 받는다 |
| `write` | `store/store.c` · `write_all` | 일부만 써진 경우 남은 부분을 이어서 쓴다 |
| | `echo/echo.c` · `send_bytes` | 파이프로 틱 번호·행동을 보낸다 |
| `close` | `map/map.c`, `store/store.c`, `echo/echo.c` | 파일·파이프를 닫는다. 자식은 자기 파이프 두 개 외의 디스크립터를 모두 닫는다 |
| `fsync` | `store/store.c` · `sync_file` | 임시 파일의 내용과 저장 폴더의 변경을 디스크에 반영한다 |
| `rename` | `store/store.c` · `write_blob` | 다 쓴 임시 파일로 저장 파일을 한 번에 교체한다 |
| `unlink` | `store/store.c` · `remove_file` | 되돌린 회차의 기록, 실패한 임시 파일, 백업한 손상 파일의 원래 이름을 지운다 |
| `link` | `store/store.c` · `backup_save` | 손상된 저장 파일을 보관한다. 같은 이름이 있으면 실패하므로 이전 백업을 덮어쓰지 않는다 |
| `mkdir` | `store/store.c` · `store_init` | `save/` 폴더를 만든다 |
| `stat` | `store/store.c` · `store_init` | 이미 있는 `save`가 폴더인지 확인한다 |
| `fcntl` | `store/store.c` · `store_lock` | `F_SETLK` 쓰기 잠금으로 두 게임의 동시 저장을 막고, `FD_CLOEXEC`를 설정한다 |

## 시그널 · 터미널 · 시간

| 시스템 콜 | 위치 | 이유 |
|---|---|---|
| `sigaction` | `core/term.c` · `set_handler` | `SIGINT`·`SIGTERM`·`SIGWINCH`는 플래그만 세우고, `SIGPIPE`는 무시한다 |
| | `echo/echo.c` · `handler` | 자식은 `SIGINT`·`SIGWINCH` 무시, `SIGTERM` 기본 동작. 부모는 `SIGPIPE` 무시 |
| | `gui/window.c` · `main` | 창 모드에서 `SIGINT`·`SIGTERM`을 받아 정리하고 끝낸다 |
| `ioctl` | `core/term.c` · `window_size` | `TIOCGWINSZ`로 터미널 크기를 확인한다 |
| `clock_gettime` | `core/clock.c` · `clock_now_ms` | `CLOCK_MONOTONIC`으로 100ms 틱을 잰다 |

## Echo 한 틱의 흐름

1. 회차를 시작할 때 `pipe` 두 번, `fork` 한 번을 Echo 수만큼 반복한다.
2. 부모가 `write`로 틱 번호를 보낸다.
3. 자식이 `read`로 받아 자기 기록의 행동을 `write`한다.
4. 부모는 `poll`로 최대 20ms 기다린 뒤 `read`한다. 응답이 없으면 부모가 가진 같은 기록을 쓴다.
5. 회차가 끝나면 `kill` → `waitpid`로 정리한다.

## 저장 한 번의 흐름

`open`(임시 파일) → `write`(체크섬과 내용) → `fsync` → `close` → `rename` → 저장 폴더 `open`·`fsync`·`close`

## 오류 처리

- 파일 입출력, `waitpid`, 파이프 송수신은 `EINTR`이면 다시 시도한다.
- `read`·`write`는 일부만 처리될 수 있으므로 필요한 길이를 채울 때까지 반복한다.
- `close`가 실패해도 같은 디스크립터 번호를 다시 닫지 않는다.
- 저장에 실패하면 게임은 계속하고 화면에 경고를 보여 준다.

## 세지 않은 함수

`opendir`·`readdir`·`closedir`(자식의 열린 디스크립터 확인), `sigemptyset`, `isatty`, ncurses와 GTK 함수는 라이브러리 함수라 위 목록에 넣지 않았다.

Linux에서 `strace -f`로 보면 `fork`는 `clone`, `open`은 `openat`처럼 다른 이름으로 보일 수 있다.
