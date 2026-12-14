# Makefile gốc của sbpipe.
#
#   make                  build/sbpipe.ko + build/sbtest + build/stress
#   make buggy            build/sbpipe_nolock.ko, build/sbpipe_sleeplock.ko
#   make check            chạy toàn bộ test (cần root)
#   make clean            xoá thư mục build/
#
#   make KDIR=/path/to/linux                       cây kernel khác (QEMU)
#   make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- KDIR=... \
#        CC=aarch64-linux-gnu-gcc TEST_LDFLAGS="-pthread -static"
#
# Cấu trúc:
#   driver/        mã nguồn kernel module (nhiều file, xem driver/sbpipe.h)
#   tests/lib/     thư viện test dùng chung
#   tests/sbtest/  test chức năng T01..T15
#   tests/stress/  stress test tự kiểm chứng
#   scripts/       thư viện shell của run_tests.sh
#   build/         mọi sản phẩm build

KDIR  ?= /lib/modules/$(shell uname -r)/build
BUILD := build
CC    ?= gcc
TEST_CFLAGS  ?= -O2 -g -Wall -Wextra -Werror -pthread
TEST_LDFLAGS ?= -pthread

DRIVER_FILES := $(wildcard driver/*.c driver/*.h) driver/Kbuild

# tên module:giá trị SBPIPE_BUG
MODULES := sbpipe:0 sbpipe_nolock:1 sbpipe_sleeplock:2

.PHONY: all module buggy tests check clean FORCE

all: module tests

module: $(BUILD)/sbpipe.ko
buggy:  $(BUILD)/sbpipe_nolock.ko $(BUILD)/sbpipe_sleeplock.ko

# Mỗi module được build trong thư mục riêng build/kmod/<tên>/ chứa liên kết
# tới các file trong driver/, nên cùng một mã nguồn cho ra 3 module khác
# nhau mà không lẫn file .o. Kbuild tự quyết định có cần build lại hay không.
define KMOD_RULE
$(BUILD)/$(1).ko: $(DRIVER_FILES) FORCE
	@mkdir -p $(BUILD)/kmod/$(1)
	@for f in $(DRIVER_FILES); do ln -sf ../../../$$$$f $(BUILD)/kmod/$(1)/; done
	$$(MAKE) -C $$(KDIR) M=$$(abspath $(BUILD)/kmod/$(1)) SBPIPE_MOD=$(1) SBPIPE_BUG=$(2) modules
	@cp $(BUILD)/kmod/$(1)/$(1).ko $$@
endef
$(foreach m,$(MODULES),$(eval $(call KMOD_RULE,$(word 1,$(subst :, ,$(m))),$(word 2,$(subst :, ,$(m))))))

# ---- chương trình test ----------------------------------------------------
TESTLIB_SRC := tests/lib/testlib.c tests/lib/blockop.c
TESTLIB_HDR := $(wildcard tests/lib/*.h)
SBTEST_SRC  := $(wildcard tests/sbtest/*.c)
STRESS_SRC  := $(wildcard tests/stress/*.c)

tests: $(BUILD)/sbtest $(BUILD)/stress

$(BUILD)/sbtest: $(SBTEST_SRC) $(TESTLIB_SRC) $(TESTLIB_HDR) $(wildcard tests/sbtest/*.h)
	@mkdir -p $(BUILD)
	$(CC) $(TEST_CFLAGS) -Itests/lib -o $@ $(SBTEST_SRC) $(TESTLIB_SRC) $(TEST_LDFLAGS)

$(BUILD)/stress: $(STRESS_SRC) $(TESTLIB_SRC) $(TESTLIB_HDR) $(wildcard tests/stress/*.h)
	@mkdir -p $(BUILD)
	$(CC) $(TEST_CFLAGS) -Itests/lib -o $@ $(STRESS_SRC) $(TESTLIB_SRC) $(TEST_LDFLAGS)

check: all
	sudo ./run_tests.sh

clean:
	rm -rf build
