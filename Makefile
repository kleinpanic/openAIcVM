# Makefile for the C-based VM project

CC            = gcc
CFLAGS       ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS     += -Iinclude -D_POSIX_C_SOURCE=200809L
EXTRA_CFLAGS ?=
TARGET        = vm
SOURCES       = src/main.c src/vm.c src/os.c
HEADERS       = $(wildcard include/*.h)
TEST_BIN      = tests/test_vm

.PHONY: all test clean

all: $(TARGET)

$(TARGET): $(SOURCES) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(EXTRA_CFLAGS) -o $@ $(SOURCES)

$(TEST_BIN): tests/test_vm.c src/vm.c src/os.c $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(EXTRA_CFLAGS) -o $@ tests/test_vm.c src/vm.c src/os.c

test: $(TARGET) $(TEST_BIN)
	./$(TEST_BIN)
	./tests/run_shell_test.sh ./$(TARGET)

clean:
	rm -f $(TARGET) $(TEST_BIN)
