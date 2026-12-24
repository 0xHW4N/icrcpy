# Runs the parts of the daemon that do not need an iPhone. Linux, from WSL: make -C ios/tests run
OUT ?= $(HOME)/iosmirror-build/ios-tests
CFLAGS := -std=gnu11 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
          -I../../shared -I../src -I../src/core
CORE := $(wildcard ../src/core/*.c)
HEADERS := $(wildcard ../src/core/*.h ../src/*.h ../../shared/*.h) check.h

run: $(OUT)/test_core $(OUT)/test_server
	$(OUT)/test_core
	$(OUT)/test_server

$(OUT)/test_%: test_%.c $(CORE) $(HEADERS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $< $(CORE) -lm -lpthread

.PHONY: run
