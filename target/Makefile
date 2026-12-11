# QNX-Scope Target Agent Makefile
# Supports QNX SDP 8.0 cross-compilation (x86_64 QEMU & aarch64le Raspberry Pi 5)

ARCH ?= x86_64
ifeq ($(ARCH),aarch64)
  QCC_VARIANT = gcc_ntoaarch64le
  TARGET = build/qnx-scope-agent-aarch64
else
  QCC_VARIANT = gcc_ntox86_64
  TARGET = build/qnx-scope-agent-x86_64
endif

CC = qcc -V$(QCC_VARIANT)
CFLAGS = -O2 -Wall -Wextra -std=gnu11 -D_QNX_SOURCE
LDFLAGS = -lsocket -lm

SRCS = src/main.c src/resmgr.c src/ipc_probe.c src/proc_sampler.c src/pi_lab.c src/telemetry_net.c
OBJS = $(patsubst src/%.c,build/$(ARCH)/%.o,$(SRCS))

.PHONY: all clean x86_64 aarch64 deploy-qemu

all: $(TARGET)

x86_64:
	$(MAKE) ARCH=x86_64

aarch64:
	$(MAKE) ARCH=aarch64

build/$(ARCH):
	mkdir -p $@

build/$(ARCH)/%.o: src/%.c src/qnx_scope_protocol.h | build/$(ARCH)
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -o $@
	@echo "[QNX-Scope] Built $@ successfully."

deploy-qemu: x86_64
	scp -P $${QNX_SSH_PORT:-2222} -o StrictHostKeyChecking=no build/qnx-scope-agent-x86_64 root@127.0.0.1:/tmp/qnx-scope-agent
	@echo "[QNX-Scope] Deployed to QNX 8.0 target at /tmp/qnx-scope-agent"

clean:
	rm -rf build
