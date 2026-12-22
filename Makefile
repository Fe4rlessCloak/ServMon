# ServMon build. The platform Source is selected per target OS;
# the core, renderer and CLI are shared. Portable GNU-make basics only.
CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -O2 -g
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
SOURCE_SRC := src/source_macos.c
else ifeq ($(UNAME_S),Linux)
SOURCE_SRC := src/source_linux.c
PLATFORM_CPPFLAGS := -D_POSIX_C_SOURCE=200809L
SOURCE_HDR := src/source_linux.h
else
$(error unsupported platform: $(UNAME_S) -- expected Darwin or Linux)
endif

CORE_SRC := src/core.c src/config.c src/render.c src/alert.c src/eventlog.c src/summary.c
SRCS     := src/main.c $(CORE_SRC) $(SOURCE_SRC)
HDRS     := src/source.h src/core.h src/config.h src/render.h src/alert.h src/eventlog.h src/summary.h src/pathutil.h

all: servmon

# A shared checkout can contain a newer executable from the other OS.
ifneq ($(shell cat build/servmon.platform 2>/dev/null),$(UNAME_S))
.PHONY: servmon
endif

servmon: $(SRCS) $(HDRS) $(SOURCE_HDR)
	$(CC) $(CPPFLAGS) $(PLATFORM_CPPFLAGS) $(CFLAGS) -o $@ $(SRCS) $(LDLIBS)
	@mkdir -p build
	@echo $(UNAME_S) > build/servmon.platform

ifeq ($(UNAME_S),Linux)
test: test-linux
test-linux:
	$(CC) $(CPPFLAGS) $(PLATFORM_CPPFLAGS) $(CFLAGS) -o tests/test_linux tests/test_linux.c $(SOURCE_SRC)
	./tests/test_linux
.PHONY: test-linux
endif

test: servmon
ifeq ($(UNAME_S),Linux)
	$(MAKE) -n UNAME_S=Darwin servmon | grep -F 'src/source_macos.c'
	$(MAKE) -Bn CPPFLAGS=-D_FORTIFY_SOURCE=2 servmon | grep -F -- '-D_FORTIFY_SOURCE=2 -D_POSIX_C_SOURCE=200809L'
endif
	$(CC) $(CPPFLAGS) $(PLATFORM_CPPFLAGS) $(CFLAGS) -o tests/test_core tests/test_core.c src/core.c src/alert.c src/eventlog.c src/config.c src/summary.c -lm
	./tests/test_core
	bash tests/smoke.sh

clean:
	rm -f servmon tests/test_core tests/test_linux build/servmon.platform

.PHONY: all test clean
