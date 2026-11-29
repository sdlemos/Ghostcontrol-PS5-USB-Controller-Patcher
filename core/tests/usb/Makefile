# Compile production USB cache reader against host FreeBSD stand-ins.
CC ?= cc
SRC := ../../src
OUT ?= build
CFLAGS ?= -std=c11 -D_DEFAULT_SOURCE -O1 -g -Wall -Wextra -Wshadow -Werror
SANITIZE ?= 1
ifeq ($(SANITIZE),1)
CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
endif
CPPFLAGS := -Istub -I$(SRC) -I$(SRC)/bt
LDLIBS := -pthread
TESTS := $(OUT)/test_hid_layout_cache $(OUT)/test_gip_startup
.PHONY: test clean
test: $(TESTS)
	@set -e; for t in $(TESTS); do echo "== $$t"; ./$$t; done
$(OUT)/test_hid_layout_cache: test_hid_layout_cache.c $(SRC)/gc_usb.c $(SRC)/gc_hid.c | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test_hid_layout_cache.c $(SRC)/gc_hid.c $(LDLIBS)
$(OUT)/test_gip_startup: test_gip_startup.c $(SRC)/controller_xbox.c | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test_gip_startup.c $(LDLIBS)
$(OUT):
	mkdir -p $@
clean:
	rm -rf $(OUT)
