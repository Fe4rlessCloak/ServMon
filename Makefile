# ServMon build. The platform Source is selected per target OS;
# the core, renderer and CLI are shared. Portable GNU-make basics only.
CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -O2 -g
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
SOURCE_SRC := src/source_macos.c
else ifeq ($(UNAME_S),Linux)
SOURCE_SRC := src/source_linux.c
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
SOURCE_HDR := src/source_linux.h
else
$(error unsupported platform: $(UNAME_S) -- expected Darwin or Linux)
endif

CORE_SRC := src/core.c src/config.c src/render.c src/alert.c src/eventlog.c src/summary.c
SRCS     := src/main.c $(CORE_SRC) $(SOURCE_SRC)
HDRS     := src/source.h src/core.h src/config.h src/render.h src/alert.h src/eventlog.h src/summary.h src/pathutil.h

all: servmon

servmon: $(SRCS) $(HDRS) $(SOURCE_HDR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $(SRCS) $(LDLIBS)

ifeq ($(UNAME_S),Linux)
test: test-linux
test-linux:
	$(CC) $(CPPFLAGS) $(CFLAGS) -o tests/test_linux tests/test_linux.c $(SOURCE_SRC)
	./tests/test_linux
.PHONY: test-linux
endif

test: servmon
	$(CC) $(CPPFLAGS) $(CFLAGS) -o tests/test_core tests/test_core.c src/core.c src/alert.c src/eventlog.c src/config.c src/summary.c -lm
	./tests/test_core
	bash tests/smoke.sh

clean:
	rm -f servmon tests/test_core tests/test_linux

.PHONY: all test clean
