CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra -Werror -std=c11 -Iinclude -D_POSIX_C_SOURCE=200809L
LDFLAGS ?=

UNAME_S := $(shell uname -s)
UNAME_M := $(shell uname -m)

SRC_C   := src/compiler.c src/runner.c src/store.c src/demos.c src/tui.c src/vm_fallback.c
SRC_ASM :=
ifeq ($(UNAME_M),arm64)
  SRC_ASM := src/asm/vm_arm64.S
endif
ifeq ($(UNAME_M),aarch64)
  SRC_ASM := src/asm/vm_arm64.S
endif
ifeq ($(UNAME_M),x86_64)
  ifneq ($(findstring MINGW,$(UNAME_S)),MINGW)
    SRC_ASM := src/asm/vm_x86_64.S
  endif
endif

TARGET  := pipevm
TESTBIN := test_pipevm

.PHONY: all test bench run clean

all: $(TARGET)

$(TARGET): $(SRC_C) src/main.c $(SRC_ASM) include/pipevm.h
	$(CC) $(CFLAGS) $(SRC_C) src/main.c $(SRC_ASM) -o $(TARGET) $(LDFLAGS)

$(TESTBIN): $(SRC_C) tests/test_pipevm.c $(SRC_ASM) include/pipevm.h
	$(CC) $(CFLAGS) $(SRC_C) tests/test_pipevm.c $(SRC_ASM) -o $(TESTBIN) $(LDFLAGS)

test: $(TESTBIN)
	./$(TESTBIN)

bench: $(TARGET)
	./$(TARGET) bench

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) $(TESTBIN) pipevm-* *.o
	rm -rf .pipevm
