CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -Iinclude

# Ubuntu는 ncursesw, macOS 기본 환경은 ncurses
CURSES := $(shell pkg-config --libs ncursesw 2>/dev/null)
ifeq ($(CURSES),)
  ifeq ($(shell uname),Darwin)
    CURSES := -lncurses
  else
    CURSES := -lncursesw
  endif
endif

# 2D 터미널 화면, 2.5D 창 화면, 두 화면이 함께 쓰는 코드(curses·GTK 없이 빌드)
TERM_SRCS := $(wildcard src/ui/*.c) src/core/term.c src/core/input.c
GUI_SRCS := $(wildcard src/gui/*.c)
CORE_SRCS := $(filter-out $(TERM_SRCS) $(GUI_SRCS),$(wildcard src/*/*.c))

TERM_OBJS := $(TERM_SRCS:.c=.o)
GUI_OBJS := $(GUI_SRCS:.c=.o)
CORE_OBJS := $(CORE_SRCS:.c=.o)
LIB_OBJS := $(TERM_OBJS) $(CORE_OBJS)
HEADERS := $(wildcard include/*.h src/map/*.h)
TESTS := $(patsubst tests/%.c,tests/bin/%,$(wildcard tests/test_*.c))

# GTK 헤더의 경고는 빼고 우리 코드만 검사한다.
GTK_CFLAGS = $(patsubst -I%,-isystem %,$(shell pkg-config --cflags gtk+-3.0 2>/dev/null))
GTK_LIBS = $(shell pkg-config --libs gtk+-3.0 2>/dev/null)

echoloop: src/main.o $(LIB_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(CURSES)

gui:
	@test -f src/gui/window.c || { echo "make gui: 창 코드(src/gui/window.c)가 아직 없습니다. (#26)"; exit 1; }
	@pkg-config --exists gtk+-3.0 2>/dev/null || { echo "make gui: GTK 3가 필요합니다."; \
		echo "  Ubuntu: sudo apt install pkg-config libgtk-3-dev"; \
		echo "  macOS : brew install pkg-config gtk+3"; exit 1; }
	@$(MAKE) --no-print-directory echoloop-gui

src/gui/window.o: CPPFLAGS += $(GTK_CFLAGS)

echoloop-gui: $(GUI_OBJS) $(CORE_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(GTK_LIBS) -lm

%.o: %.c $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

tests/bin/%: tests/%.c $(LIB_OBJS)
	@mkdir -p tests/bin
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $^ $(CURSES)

# 화면 흐름 테스트: curses 없이 공통 코드만 연결해 분리를 확인한다.
tests/bin/test_flow: tests/test_flow.c $(CORE_OBJS)
	@mkdir -p tests/bin
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $^

# 2.5D 장면 테스트: GTK 없이 장면 코드와 공통 코드만 연결한다.
tests/bin/test_scene: tests/test_scene.c src/gui/scene.o $(CORE_OBJS)
	@mkdir -p tests/bin
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $^ -lm

test: $(TESTS)
	@for t in $(TESTS); do echo "== $$t"; ./$$t || exit 1; done

tests/bin/validate_maps: tools/validate_maps.c src/map/map.o $(HEADERS)
	@mkdir -p tests/bin
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ tools/validate_maps.c src/map/map.o

validate-maps: tests/bin/validate_maps
	./tests/bin/validate_maps

tests/bin/verify_solutions: maps/solutions/verify.c src/map/map.o src/sim/step.o $(HEADERS)
	@mkdir -p tests/bin
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< src/map/map.o src/sim/step.o

verify-solutions: tests/bin/verify_solutions
	./tests/bin/verify_solutions

valgrind: $(TESTS)
	@set -e; for t in $(TESTS); do \
		echo "== valgrind $$t"; \
		valgrind --leak-check=full --show-leak-kinds=all \
			--errors-for-leak-kinds=definite,indirect,possible \
			--track-fds=yes --error-exitcode=1 ./$$t; \
	done

clean:
	rm -f echoloop echoloop-gui src/main.o $(LIB_OBJS) $(GUI_OBJS)
	rm -rf tests/bin

.PHONY: gui test clean validate-maps verify-solutions valgrind
