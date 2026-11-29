# PR34 4fcb1fb: compile the production readback parser on host, ASan/UBSan.
CC ?= cc
SRC := ../../src
OUT ?= build
CFLAGS ?= -std=c11 -D_DEFAULT_SOURCE -O1 -g -Wall -Wextra -Wshadow -Werror
SANITIZE ?= 1
ifeq ($(SANITIZE),1)
CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
endif
.PHONY: test clean
test: $(OUT)/test_rumble_parse
	./$(OUT)/test_rumble_parse
$(OUT)/test_rumble_parse: test_rumble_parse.c $(SRC)/bt/vpad_rumble_rs.h | $(OUT)
	$(CC) -I$(SRC)/bt $(CFLAGS) -o $@ test_rumble_parse.c
$(OUT):
	mkdir -p $(OUT)
clean:
	rm -rf $(OUT)
