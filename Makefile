CC ?= gcc
CROSS ?=
ifneq ($(CROSS),)
CC := $(CROSS)gcc
endif
CFLAGS ?= -std=c11 -Wall -Wextra -O2 -D_GNU_SOURCE
SRC := src/tier.c src/json.c src/html.c src/rule.c src/source.c src/library.c src/ime.c
OUT := build/banana-booksource

.PHONY: all test clean

all: $(OUT)

build:
	mkdir -p build

$(OUT): src/main.c src/cli_library.c $(SRC) src/bbs.h | build
	$(CC) $(CFLAGS) -o $@ src/main.c src/cli_library.c $(SRC)

build/test-bbs: tests/test_bbs.c $(SRC) src/bbs.h | build
	$(CC) $(CFLAGS) -o $@ tests/test_bbs.c $(SRC)

test: build/test-bbs
	./build/test-bbs

clean:
	rm -rf build
