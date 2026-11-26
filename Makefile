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

SRCS := $(wildcard src/*.c src/*/*.c)
OBJS := $(SRCS:.c=.o)
LIB_OBJS := $(filter-out src/main.o,$(OBJS))
HEADERS := $(wildcard include/*.h src/map/*.h)
TESTS := $(patsubst tests/%.c,tests/bin/%,$(wildcard tests/test_*.c))

echoloop: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(CURSES)

%.o: %.c $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

tests/bin/%: tests/%.c $(LIB_OBJS)
	@mkdir -p tests/bin
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $^ $(CURSES)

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
	rm -f echoloop $(OBJS)
	rm -rf tests/bin

.PHONY: test clean validate-maps verify-solutions valgrind
