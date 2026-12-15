# RTLab - QNX SDP 8.0 build
#
#   source ~/qnx800/qnxsdp-env.sh        (Linux/macOS host)
#   C:\qnx800\qnxsdp-env.bat            (Windows host)
#   make
#
# Produces, in build/$(TARGET)/:
#   rtlab      the jitter benchmark (pulse, posix, sleep, naive, spin)
#   pilab      the priority inheritance experiment
#   rtlab_rm   resource manager exposing /dev/rtlab
#
# Override the target with:  make TARGET=gcc_ntoaarch64le

# Plain "=", not "?=": GNU make predefines CC=cc, so "?=" would leave the
# built-in in place and the build would call cc instead of qcc. A command
# line override (make CC=...) still wins.
CC       = qcc
TARGET  ?= gcc_ntox86_64

WARN     = -Wall -Wextra -Wno-unused-parameter
# gnu11 rather than c11: -std=c11 defines __STRICT_ANSI__, which can hide the
# QNX extensions this project exists to discuss (TimerTimeout, ThreadCtl,
# SYSPAGE_ENTRY). _QNX_SOURCE asks the QNX headers for all of them explicitly.
CSTD     = -std=gnu11 -D_POSIX_C_SOURCE=200809L -D_QNX_SOURCE
OPT     ?= -O2 -g
QCCFLAGS = -V$(TARGET) $(OPT) $(WARN) $(CSTD)
LDLIBS   = -lm

BUILD    = build/$(TARGET)
COMMON   = src/util.c src/stats.c

.PHONY: all clean install deploy

all: $(BUILD)/rtlab $(BUILD)/pilab $(BUILD)/rtlab_rm

$(BUILD):
	@mkdir -p $(BUILD)

$(BUILD)/rtlab: src/rtlab.c src/loops.c $(COMMON) src/rtlab.h | $(BUILD)
	$(CC) $(QCCFLAGS) -o $@ src/rtlab.c src/loops.c $(COMMON) $(LDLIBS)

$(BUILD)/pilab: src/pilab.c $(COMMON) src/rtlab.h | $(BUILD)
	$(CC) $(QCCFLAGS) -o $@ src/pilab.c $(COMMON) $(LDLIBS)

$(BUILD)/rtlab_rm: src/rtlab_rm.c src/loops.c $(COMMON) src/rtlab.h | $(BUILD)
	$(CC) $(QCCFLAGS) -o $@ src/rtlab_rm.c src/loops.c $(COMMON) $(LDLIBS)

# Copy the binaries to a running QNX target over ssh.
#   make deploy TARGET_HOST=192.168.1.50
TARGET_HOST ?= 127.0.0.1
TARGET_DIR  ?= /data/home/qnxuser

deploy: all
	scp $(BUILD)/rtlab $(BUILD)/pilab $(BUILD)/rtlab_rm \
	    qnxuser@$(TARGET_HOST):$(TARGET_DIR)/

install: all
	install -m 0755 $(BUILD)/rtlab $(BUILD)/pilab $(BUILD)/rtlab_rm $(TARGET_DIR)/

clean:
	rm -rf build
