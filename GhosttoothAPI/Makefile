# GhosttoothAPI — separate companion ELF. Not an OpenProspero module.
# Load this on the console ELF loader (port 9021). The native app talks to it
# on GC_APP_SERVICE_PORT and can also push this file if it is packaged.
PS5_HOST ?= ps5
PS5_PORT ?= 9021
.DEFAULT_GOAL := all

ifneq ($(MAKECMDGOALS),host-routing-test)
    ifdef PS5_PAYLOAD_SDK
        include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
    else
        $(error PS5_PAYLOAD_SDK is undefined)
    endif
endif

VARIANT ?= resident
# Bluetooth rumble read-back is opt-in and not console-validated.
RUMBLE_READBACK ?= 0
override VARIANT := $(strip $(VARIANT))
override RUMBLE_READBACK := $(strip $(RUMBLE_READBACK))
allowed_option = $(and $(filter 1,$(words $(1))),$(filter $(2),$(1)))
VALID_VARIANTS := resident resident-no-capture diagnostic gh5-diagnostic gh5-precision gh5-raw gh5-neutral gh5-mapped
ifeq ($(call allowed_option,$(RUMBLE_READBACK),0 1),)
    $(error RUMBLE_READBACK must be 0 or 1)
endif
ifeq ($(call allowed_option,$(VARIANT),$(VALID_VARIANTS)),)
    $(error VARIANT must be one of: $(VALID_VARIANTS))
endif
ifeq ($(VARIANT),diagnostic)
ELF := GhosttoothAPI-diagnostic.elf
else ifeq ($(VARIANT),resident-no-capture)
ELF := GhosttoothAPI-resident-no-capture.elf
else ifeq ($(VARIANT),gh5-diagnostic)
ELF := GhosttoothAPI-GH5-diagnostic.elf
else ifeq ($(VARIANT),gh5-precision)
ELF := GhosttoothAPI-GH5-precision.elf
else ifneq ($(filter $(VARIANT),gh5-raw gh5-neutral gh5-mapped),)
ELF := GhosttoothAPI-$(VARIANT).elf
else
ELF := GhosttoothAPI.elf
endif
PORT ?= 39073
ROOT := ..
SRC := $(ROOT)/core/src
PORTS ?= $(PS5_PAYLOAD_SDK)/target/user/homebrew

SOURCES := \
	$(SRC)/gc_app_service.c \
	$(SRC)/gc_runtime_commands.c \
	$(SRC)/gc_app_pad.c \
	$(SRC)/gc_config.c \
	$(SRC)/gc_controller_commands.c \
	$(SRC)/gc_profile.c \
	$(SRC)/gc_ini.c \
	$(SRC)/gc_ipc.c \
	$(SRC)/gc_log_tail.c \
	$(SRC)/gc_service_output.c \
	$(SRC)/gc_service_features.c \
	$(SRC)/gc_connection_notices.c \
	$(SRC)/gc_console_id.c \
	$(SRC)/gc_setup.c \
	$(SRC)/gc_autocompat.c \
	$(SRC)/gc_hid.c \
	$(SRC)/gc_rawmap.c \
	$(SRC)/gc_bluetooth.c \
	$(SRC)/gc_bt.c \
	$(SRC)/gc_bt_hci.c \
	$(SRC)/bt/host.c \
	$(SRC)/bt/le.c \
	$(SRC)/bt/generic.c \
	$(SRC)/bt/profiles.c \
	$(SRC)/bt/hci_usb.c \
	$(SRC)/bt/hci_rx.c \
	$(SRC)/bt/usb_desc.c \
	$(SRC)/bt/smp_crypto.c \
	$(SRC)/bt/crc32.c \
	$(SRC)/bt/util.c \
	$(SRC)/bt/log.c \
	$(SRC)/gc_usb.c \
	$(SRC)/controller_ds4.c \
	$(SRC)/controller_mamba.c \
	$(SRC)/controller_nintendo.c \
	$(SRC)/controller_xbox.c \
	$(SRC)/controller_ds3.c \
	$(SRC)/usb_helpers.c \
	$(SRC)/bt/ps5_vpad.c \
	$(SRC)/gc_service_audio.c \
	$(SRC)/audio/gc_audio.c \
	$(SRC)/audio/gc_audio_settings.c \
	$(SRC)/audio/gc_audio_dsp.c \
	$(SRC)/audio/gc_audio_capture.c \
	$(SRC)/audio/gc_audio_capture_sce.c \
	$(SRC)/gc_service_capture.c \
	$(SRC)/audio/gc_audio_avdtp.c \
	$(SRC)/audio/gc_audio_codec.c \
	$(SRC)/audio/gc_audio_controls.c \
	$(SRC)/gc_file_safety.c \
	$(SRC)/gc_title_pause.c \
	$(SRC)/gc_support_report.c \
	$(SRC)/gc_stick_calibration.c \
	$(SRC)/gc_service_inject.c \
	$(SRC)/gc_update.c \
	$(SRC)/gc_update_policy.c \
	$(SRC)/gc_install.c \
	$(SRC)/gc_notify.c \
	$(SRC)/gc_ca_bundle.S

# Explicit additive diagnostic closure: the real ordinary service modules only.
# Full resident sources above remain the default and are never replaced.
ifeq ($(VARIANT),diagnostic)
SOURCES := $(addprefix $(SRC)/,$(addsuffix .c,gc_app_service gc_runtime_commands gc_app_pad gc_config gc_controller_commands gc_profile gc_ini gc_ipc gc_log_tail gc_service_audio gc_service_capture audio/gc_audio audio/gc_audio_capture audio/gc_audio_capture_sce audio/gc_audio_settings audio/gc_audio_dsp gc_file_safety))
VARIANT_CFLAGS := -DGC_APP_SERVICE_DIAGNOSTIC=1
endif
ifeq ($(VARIANT),resident-no-capture)
VARIANT_CFLAGS := -DGC_APP_SERVICE_NO_AUDIO_CAPTURE=1
endif
ifeq ($(VARIANT),gh5-diagnostic)
VARIANT_CFLAGS := -DGC_GH5_USB_DIAGNOSTIC=1 -DGC_GH5_DIAGNOSTIC_LOG_LIMIT=256
endif
ifneq ($(filter $(VARIANT),gh5-precision gh5-mapped),)
VARIANT_CFLAGS += -DGC_GH5_VDA_ZERO_RESERVED=1 -DGC_GH5_TCP_ONLY=1 -DGC_GH5_TCP_PREFLIGHT_MS=750
endif
ifeq ($(VARIANT),gh5-precision)
VARIANT_CFLAGS += -DGC_GH5_USB_DIAGNOSTIC=1 -DGC_GH5_PRECISION_DIAGNOSTIC=1
endif

# Public PR #29 variants are independent of the private GH5 marker modes.
ifeq ($(VARIANT),gh5-raw)
VARIANT_CFLAGS += -DGC_GH5_MODE=1
endif
ifeq ($(VARIANT),gh5-neutral)
VARIANT_CFLAGS += -DGC_GH5_MODE=2
endif
ifeq ($(VARIANT),gh5-mapped)
VARIANT_CFLAGS += -DGC_GH5_MODE=3
endif
# R6 trace is strictly diagnostic; does not alter state machine, bind, retry or USB.
ifneq ($(filter $(VARIANT),gh5-diagnostic gh5-precision gh5-mapped),)
VARIANT_CFLAGS += -DGC_VPAD_TEST_TRACE=1 -DGC_GH5_KLOG_R8=1 -DGC_GH5_TEST_TAG=\"GH5-PROBE-V19.6-20261128\" -DGC_GH5_PROBE_PATH_TRACE=1
endif

GC_BUILD_REVISION := $(shell git -C $(ROOT) describe --always --dirty 2>/dev/null || echo GH5-V19.6-source-bundle)
VARIANT_CFLAGS += -DGC_BUILD_REVISION=\"$(GC_BUILD_REVISION)\" -DGC_BUILD_VARIANT=\"$(VARIANT)\"

# CA path must be set before CFLAGS so .incbin embeds the real bundle.
GC_CA_BUNDLE ?= $(PORTS)/etc/ca-bundle.crt

CFLAGS := -std=c11 -D_DEFAULT_SOURCE= -Wall -Wextra -Wshadow -Werror -O2 -fPIC \
	-fno-stack-protector -ffunction-sections -fdata-sections \
	-D__PROSPERO__ -DGC_AUTOCOMPAT_USB=1 $(VARIANT_CFLAGS) -DGC_VPAD_RUMBLE_READBACK=$(RUMBLE_READBACK) -DGC_APP_SERVICE_PORT=$(PORT) -DGC_IPC_BIND_LAN=1 \
	-I$(SRC) -I$(SRC)/bt -I$(PORTS)/include \
	-DGC_CA_BUNDLE_PATH=\"$(GC_CA_BUNDLE)\"

# Resident updater needs curl + TLS stack against the public GitHub releases API.
LDFLAGS := -Wl,--gc-sections,--build-id=sha1 -L$(PS5_PAYLOAD_SDK)/target/lib -L$(PORTS)/lib \
	-lScePad -lSceUserService -lSceNotification -lkernel -lkernel_sys -ldl \
	-lSceSystemService -lcurl -lssl -lcrypto -lpsl -lzstd -lminizip -lz -ljson-c -lpthread -lm

# Host regression tests. The `test` target below deploys to the console.
.PHONY: host-routing-test
host-routing-test:
	bash ../run_host_tests.sh

all: $(ELF)

.PHONY: klog-check
klog-check: GhostControl-Klog-Check.elf

GhostControl-Klog-Check.elf: ../tools/diagnostics/klog-check.c $(SRC)/gc_notify.c $(SRC)/gc_notify.h Makefile
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 -I$(SRC) \
		../tools/diagnostics/klog-check.c $(SRC)/gc_notify.c \
		-Wl,--gc-sections,--build-id=sha1 -lSceNotification -lkernel_sys -o $@

$(ELF): $(SOURCES) $(wildcard $(SRC)/*.h $(SRC)/bt/*.h $(SRC)/audio/*.h) Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(SOURCES) $(LDFLAGS) -o $@

clean:
	rm -f $(ELF)

test: $(ELF)
	$(PS5_DEPLOY) -h $(PS5_HOST) -p $(PS5_PORT) $^
