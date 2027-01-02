# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS (current release: WP-10-project_restructure-fix1)
# File: Makefile
#
# Targets:
#   make            - build the kernel ELF (build/opencube.elf)
#   make all        - WP-13 full pipeline: kernel + ISO + SRC zip + OTA
#   make kernel     - kernel ELF only (the pre-WP-13 `make all` goal)
#   make iso        - build bootable ISO (build/opencube.iso)  [BIOS + UEFI]
#   make src-zip    - deterministic source zip (git archive; fixed order,
#                     fixed mtimes, fixed permissions)
#   make ota        - OTA update package (tools/make_update_pkg.sh)
#   make reproducible-check
#                   - WP-13: two clean builds, byte-compare the ELF
#   make run-bios   - boot the ISO in QEMU (BIOS/SeaBIOS)
#   make run-uefi   - boot the ISO in QEMU (UEFI/OVMF)
#   make shot-bios  - run-bios and capture a screenshot
#   make shot-uefi  - run-uefi and capture a screenshot
#   make clean      - remove build artifacts
#   make dist       - build a source zip + ISO into dist/
#
# Toolchain: set OC_TOOLS env var to your toolchain root (e.g. /usr for
# system-installed, or a custom path if you extracted packages manually).
# OVMF_FD / QEMU_DATADIR / SEABIOS_DIR default to standard system paths.

OC_ROOT   := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
BUILD     := $(OC_ROOT)/build
ISO_DIR   := $(OC_ROOT)/iso
DIST      := $(OC_ROOT)/dist

# ---- WP-13-build_system: target architecture dispatch ----------------
# ARCH selects the machine the build targets.  x86_64 (the default) is
# the full Open Cube OS kernel; arm64 / riscv build the per-architecture
# bring-up shells under arch/<name>/ (real bare-metal entry + UART +
# heartbeat; the full per-arch kernels are later work packages).  The
# x86_64 body of this Makefile is skipped entirely for cross builds.
ARCH ?= x86_64
ifeq ($(filter $(ARCH),x86_64 arm64 riscv),)
$(error unsupported ARCH '$(ARCH)' - supported: x86_64 arm64 riscv)
endif

ifneq ($(ARCH),x86_64)
# cross build: the per-arch build.mk replaces the whole x86_64 body below
include $(OC_ROOT)/ocos/kernel/arch/$(ARCH)/build.mk
else

# ---- WP-13-build_system: multi-configuration (spec 5.7) ---------------
# The .config file is a make fragment (CONFIG_X=y|n) written by
# `make defconfig` or `make menuconfig`; command-line overrides win.
#
# WP-runtime-hardening 4.7 (spec 4.7): CONFIG_TUI is a TRI-STATE knob
# for the TUI plane (the services/tui L0 bodies + the 9 tui* L1 apps):
#   n (DEFAULT) - NOT BUILT.  The services/tui/src bodies are filtered
#                 out of KERNEL_C and tools/gen_userprogs.py skips the
#                 9 tui* app folders, so their images, registry entries
#                 and i18n resources all disappear together.
#   h           - compiled but FULLY HIDDEN: every tui* entry is
#                 unlisted (k_hidden[]) AND direct invocation is
#                 intercepted at the execve resolution funnel
#                 (OC_CONFIG_TUI_HIDDEN, MSG_TUI_ENTRY_BLOCKED).
#   y           - fully open: all 9 tui* commands listed + runnable.
# The CJK display pipeline (font / encoding / render / console_cn) is
# always compiled in (display root service); the surviving hardware
# profile knobs (NVME / AHCI / VIRTIO_BLK) are unchanged and
# config_gen.h stubs their APIs when off.
-include $(OC_ROOT)/.config
CONFIG_TUI       ?= n
CONFIG_NVME       ?= y
CONFIG_AHCI       ?= y
CONFIG_VIRTIO_BLK ?= y

# Tools (resolved via PATH)
CC        ?= gcc
LD        ?= ld
NASM      ?= nasm
QEMU      ?= qemu-system-x86_64
# Override these via env if your tools are in a non-standard location:
#   export OC_TOOLS=/path/to/toolchain
#   export OVMF_FD=/path/to/OVMF.fd
OC_TOOLS  ?= /usr
OVMF_FD   ?= $(OC_TOOLS)/share/ovmf/OVMF.fd
QEMU_DATADIR ?= $(OC_TOOLS)/share/qemu
SEABIOS_DIR  ?= $(OC_TOOLS)/share/seabios

# Compiler / linker flags — freestanding, no redzone, no PIE, no stack protector.
# OC_RELEASE_VERSION is baked into the kernel banner + uname + update
# check (WP-10u). Override for the end-to-end update test:
#   make OC_RELEASE_VERSION=WP-10c-test1
# v1.0.0 (2026-10-24): the release version is now a fixed literal in the
# Makefile. It replaced the historical `git describe --tags` derivation
# (FINDING #1, HANDOVER 1.3, WP-10-AUDIT_P2-fix2) that served the
# internal engineering phase (WP-* tags). The ?= override still wins for
# the E2E update test. Engineering history remains in CHANGELOG and git.
# v2.0.0 (2026-10-25): the breaking ring-3 release - L0 restructured
# (core/drivers/services/boot/recovery), boots into the ring-3 service
# surface (ush + SYS_L1SVC), register-class interfaces removed.
# 3.0.0-WP06e: the default tracks the current milestone.  The WP06a/b/c
# release builds ran with the WP-04 default still set, so the shipped
# ISO banners say 3.0.0-WP04 - a build-parameter miss, fixed here for
# every future build (the released artifacts themselves stay as-is).
OC_RELEASE_VERSION ?= 3.0.0-WP-11b-realtek-wired-nic-fix5
# BUG-0347 (RUNTIME): monotonic build id baked into the kernel and
# published by the server-side version.json - makes the update check a
# numeric comparison instead of a string equality (see svc_selfhost_update.h).
# Base: "git rev-list --count HEAD" of the built tree; override for tests:
#   make OC_KERNEL_BUILD=42
# v1.0.0 (2026-10-24): +21 alignment offset. The published build ids
# were baked from an engineering tree whose git history ran 21 commits
# longer than the public repo main (WP-14-docs_release shipped build
# 274 at public count 253). The OTA update check compares build ids
# numerically (BUG-0347), so the public sequence must continue above
# the already-published 274. The offset keeps one-build-per-commit
# monotonicity: the v1.0.0 tag sits at public count 257 -> build 278.
OC_KERNEL_BUILD_OFFSET := 21
OC_KERNEL_BUILD ?= $(shell expr $$(git -C $(OC_ROOT) rev-list --count HEAD 2>/dev/null || echo 0) + $(OC_KERNEL_BUILD_OFFSET))

# ---- Source tree (3.0.0-WP03 G2 layout: the src/L0 service kernel) ----
# One folder per module.  All include paths are exported to the compiler so
# every #include stays a plain basename include (multi -I strategy).
# NOTE: must be defined BEFORE CFLAGS because CFLAGS uses := (immediate).
#   src/L0/boot/     - the boot composition root: core_boot_entry.S / long_mode /
#                      multiboot2 / grub_boot_stub + core_boot_main.c (ex main.c),
#                      the L1 launcher and the boot self-tests.  May call
#                      into every layer (it is the top of the dependency
#                      chain).
#   src/L0/core/     - kernel mechanisms (sched/sync/timer/usermode/
#                      registry/kcap/crash + mem/ + lib/ + generated/) and
#                      core/arch/{x86_64,arm64,riscv}.  Depends on nothing
#                      above it.
#   src/L0/drivers/  - hardware drivers, one folder per family.
#   src/L0/services/ - root services, folder == interface facet:
#                      fs block net(audio-merged nic) audio font encoding
#                      display loader selfhost | sysapi ipc klog health
#                      crash (+time power crypto camera usb bodies)
#   src/L1/          - ring-3 user applications: ush (the boot shell, the
#                      only OC_L1_APP_DECL application) + the embedded
#                      test programs (built by `make l1apps`)
# 3.0.0-WP03 G1 deletions (still true): recovery/ (the oc> environment
# shell), tui/ (the TUI framework + desktop), the IME (pinyin engine) -
# the whole L0 user plane is gone.  G2 dissolved the old chinese/ and
# services/l1/ grab-bags into font / encoding / display + sysapi / ipc /
# loader + boot.
KERNEL_DIRS := ocos/kernel ocos/kernel/arch/x86_64 \
               ocos/services ocos/drivers \
               $(patsubst %/,%,$(wildcard ocos/services/*/src)) \
               $(patsubst %/,%,$(wildcard ocos/drivers/*/)) \
               $(patsubst %/,%,$(wildcard ocos/drivers/*/src)) \
               tests/drv_framework
# 3.0.0-WP08: drivers/*/src picks up the driver-framework module
# (ocos/drivers/framework/{interface,src} - NAK interface isolation,
# mirroring the services/ layout), and tests/drv_framework compiles
# the VERIFICATION VIRTUAL DRIVERS into every kernel image (they are
# test scaffolding living in tests/, NOT ocos/drivers/ members; a
# new verification driver = one new .c file, no table edit anywhere).
# NOTE: core/generated is deliberately NOT in KERNEL_DIRS: it only holds
# the stage-2 generated grub_boot_data.c, which is compiled separately
# (GRUB_DATA_OBJ) and linked in the second link stage only.  Its -I path
# IS exported (WP-10-tui-qa): version_gen.h lives there and is included
# by the objects that embed the release version.
KERNEL_INC := $(foreach d,$(KERNEL_DIRS) tools,-I$(OC_ROOT)/$(d)) \
              -I$(OC_ROOT)/ocos/drivers -I$(OC_ROOT)/ocos/services \
              -I$(OC_ROOT)/ocos/kernel/generated \
              $(foreach d,$(wildcard ocos/services/*/interface),-I$(OC_ROOT)/$(d)) \
              $(foreach d,$(wildcard ocos/drivers/*/interface),-I$(OC_ROOT)/$(d)) \
              -I$(OC_ROOT)/include

# ---- Embedded user programs (embed chain, HANDOVER 2.3 gap) ----
# ocos/kernel/userprogs_data.h is included by core_usermode.c (the
# ring-3 images are mapped from these arrays) but was maintained by
# MANUAL tool runs:
# the Makefile had ZERO rules touching it, so a clean rebuild silently
# shipped stale embedded programs (the fix1 int3_user incident class).
# Two guards now exist:
#   make userprogs        - regenerate the header from userprogs/ sources
#                           (asm via tools/embed_userprog.py, C via
#                           tools/build_c_userprog.py; needs nasm+gcc)
#   make userprogs-check  - fail when any source is >2 s newer than the
#                           header (2 s slack absorbs fresh-clone mtime
#                           jitter); wired into `make dist` so the
#                           release path can never ship stale programs
EMBED_PY        := tools/embed_userprog.py
BUILD_C_PY      := tools/build_c_userprog.py
BUILD_SOLIB_PY  := tools/build_solib.py
# The embed chain covers every embedded image: asm progs, C progs, the six
# dynamic-link programs (pie / pie-foo recipes), libfoo.c (solib leg) and
# libs/ld_so.c (ld.so itself, ld_so.ld @ 0x10000000).
# 3.0.0-WP04: folder apps join the staleness gate - a newer source
# under any app folder (or the shared header library) must refresh the
# generated header exactly like a legacy flat program does.
# WP06g2: the per-app i18n resources ride the staleness set too - a
# changed en/zh json must regenerate the embedded tables exactly like
# a changed .c does (live-caught: the hint sweep updated all 548 json
# files and `make all` kept the stale header because json was not in
# the dependency set).
USERPROG_SRCS   := $(wildcard $(OC_ROOT)/ocos/l1apps/*.asm) $(wildcard $(OC_ROOT)/ocos/l1apps/*.c) $(OC_ROOT)/ocos/l1apps/ld_so.c \
                   $(wildcard $(OC_ROOT)/ocos/l1apps/*/*.c) $(wildcard $(OC_ROOT)/ocos/l1apps/*/*.asm) $(wildcard $(OC_ROOT)/ocos/interface/*.h) \
                   $(wildcard $(OC_ROOT)/ocos/l1apps/*/i18n/*.json) $(wildcard $(OC_ROOT)/ocos/l1apps/_i18n/*/*.json)
USERPROGS_HDR   := ocos/kernel/userprogs_data.h

CFLAGS    := -ffreestanding -fno-stack-protector -fno-pie -fno-pic \
             -mno-red-zone -mno-sse -mno-mmx -mno-3dnow -mcmodel=kernel \
             -fno-asynchronous-unwind-tables -Wall -Wextra -Werror \
             -O2 -g -std=gnu11 $(KERNEL_INC) \
             -DOC_RELEASE_VERSION=\"$(OC_RELEASE_VERSION)\" \
             -DOC_KERNEL_BUILD=$(OC_KERNEL_BUILD) \
             -MMD -MP
ASFLAGS   := -f elf64 -F dwarf -g

# ---- WP-13-build_system: content-addressed compile cache --------------
# OC_CC wraps every C compile through tools/oc_cc.sh: cache key = compiler
# identity + flags + source hash + header-content hashes (from -MM).  Hits
# restore the .o AND .d; misses compile for real and store both.  Disable
# with OC_CACHE_OFF=1; relocate with OC_CACHE_DIR=...; stats via
# `make cache-stats`.  Hits are byte-identical to fresh compiles, so the
# cache is safe for reproducible-check.
OC_CC := bash $(OC_ROOT)/tools/oc_cc.sh $(CC)
LDFLAGS   := -n -nostdlib -T $(OC_ROOT)/ocos/kernel/arch/x86_64/linker.ld -z max-page-size=0x1000 -z noexecstack

# Sources (recursive over KERNEL_DIRS)
# ocos/kernel/core_boot_grubstub.c is compiled separately (stage-1 link
# only); filter it out of the kernel-proper object list.
KERNEL_C    := $(foreach d,$(KERNEL_DIRS),$(wildcard $(OC_ROOT)/$(d)/*.c))
KERNEL_C    := $(filter-out %core_boot_grubstub.c,$(KERNEL_C))
KERNEL_ASM_B := $(wildcard $(OC_ROOT)/ocos/kernel/core_boot_*.S)
KERNEL_ASM_K := $(wildcard $(OC_ROOT)/ocos/kernel/arch/x86_64/*.S)
# WP-13 multi-config source filtering: individual block drivers for
# the hardware profile options (self-registering drivers; the init
# calls in main.c are macro-stubbed by config_gen.h).
# WP-runtime-hardening 4.7: CONFIG_TUI=n drops the L0 "tui" service
# bodies (services/tui/src/*) - the L1SVC cat-20 ops then return clean
# -1s exactly like the 2.1.0 CONFIG_TUI=n off-path (no consumer
# outside services/tui references them).
ifeq ($(CONFIG_TUI),n)
# NOTE: a make pattern carries ONE %-wildcard (a second % is literal),
# so the drop is spelled with the full $(OC_ROOT) prefix.
KERNEL_C    := $(filter-out $(OC_ROOT)/ocos/services/tui/src/%.c,$(KERNEL_C))
endif
ifeq ($(CONFIG_NVME),n)
KERNEL_C    := $(filter-out %drv_storage_nvme.c,$(KERNEL_C))
endif
ifeq ($(CONFIG_AHCI),n)
KERNEL_C    := $(filter-out %drv_storage_ahci.c,$(KERNEL_C))
endif
ifeq ($(CONFIG_VIRTIO_BLK),n)
KERNEL_C    := $(filter-out %drv_storage_virtio_blk.c,$(KERNEL_C))
endif

KERNEL_OBJ  := $(patsubst $(OC_ROOT)/%.c,$(BUILD)/%.o,$(KERNEL_C)) \
               $(patsubst $(OC_ROOT)/ocos/kernel/%.S,$(BUILD)/boot_%.o,$(KERNEL_ASM_B)) \
               $(patsubst $(OC_ROOT)/ocos/kernel/arch/%.S,$(BUILD)/core/arch/%.o,$(KERNEL_ASM_K))

KERNEL     := $(BUILD)/opencube.elf
KERNEL_ISO := $(BUILD)/opencube.iso

# WP-10d-pre (rule-9 self-sufficiency): two-stage link.  Stage 1 links
# the kernel without the embedded boot data; tools/embed_grub.py then
# generates kernel/generated/grub_boot_data.c from the GRUB i386-pc
# boot/core images (grub-mkimage) + the stage-1 ELF; stage 2 links the
# final kernel with that data.  The in-system abdisk / install /
# grub-install commands use it to make a disk bootable from the shell.
GEN_DIR     := $(OC_ROOT)/ocos/kernel/generated
GRUB_DATA_C := $(GEN_DIR)/grub_boot_data.c
GRUB_DATA_OBJ := $(BUILD)/grub_boot_data.o
STUB_OBJ    := $(BUILD)/grub_boot_stub.o
BASE_ELF    := $(BUILD)/opencube_base.elf

# ---- WP-10-tui-qa (build integrity): version recompile trigger --------
# OC_RELEASE_VERSION / OC_KERNEL_BUILD are -D flags, and -D flags are NOT
# part of the -MMD .d dependency graph.  Incremental builds therefore kept
# the banner/uname/update-check string baked into the LAST compile of
# main.o / shell_lang.o / ota_update.o while the linked code was new
# (observed live: an ISO booted a "-ga4d5342" banner over -ga29ac53 code).
# version_gen.h regenerates whenever the version changes (cmp-guarded, so
# unchanged versions do not thrash mtimes); the three objects include it,
# their .d files pick it up, and the next make recompiles exactly them.
VERSION_GEN := $(GEN_DIR)/version_gen.h
$(VERSION_GEN): FORCE
	@mkdir -p $(GEN_DIR)
	@{ echo '/* Generated by the Makefile - build stamp + recompile trigger'; \
           echo ' * for the release version (WP-10-tui-qa; see Makefile note).'; \
           echo ' * The -D OC_RELEASE_VERSION / OC_KERNEL_BUILD flags remain the'; \
           echo ' * authoritative value source; this header only makes their'; \
           echo ' * change visible to the dependency graph. */'; \
           echo '#define OC_VERSION_STAMP "$(OC_RELEASE_VERSION) build $(OC_KERNEL_BUILD)"'; \
         } > $(VERSION_GEN).tmp
	@if ! cmp -s $(VERSION_GEN).tmp $(VERSION_GEN); then \
           mv -f $(VERSION_GEN).tmp $(VERSION_GEN); \
           echo "make: regenerated $$@ ($(OC_RELEASE_VERSION))"; \
         else rm -f $(VERSION_GEN).tmp; fi
FORCE:
.PHONY: FORCE

# ---- WP-all-drivers-datasheet-rebase: cross-component version parity ----
# OCIRE generates its stamp from the SAME two variables as the kernel
# (ocire.mk: OCIRE_VERSION ?= $(OC_RELEASE_VERSION), OCIRE_BUILD =
# $(OC_KERNEL_BUILD)), so the two headers cannot disagree *after a build*.
# They did disagree in the committed tree: both generated headers are
# tracked by git, but the release commit only ever refreshed
# ocos/kernel/generated/version_gen.h - ocire/generated/ocire_version_gen.h
# sat at build 539 while the kernel said 546, and because `make all` does
# not depend on the OCIRE target, nothing refreshed it either.
#
# The fix is mechanical rather than a reminder: every ISO-level target
# runs this guard, which regenerates BOTH headers from the live formulas
# and then fails the build if the two disagree. It is a real assertion,
# not a warning, so a stale OCIRE stamp can never ship again.
VERSION_PARITY := $(GEN_DIR)/version_parity.stamp
$(VERSION_PARITY): $(VERSION_GEN) FORCE
	@mkdir -p $(GEN_DIR)
	@bash $(OC_ROOT)/tools/check_version_parity.sh "$(OC_RELEASE_VERSION)" "$(OC_KERNEL_BUILD)"

# ---- WP-13 multi-config: generated macro header ----------------------
# OC_CONFIG_* + optional-module stubs; cmp-guarded so unchanged values
# do not thrash mtimes (includers' .d files trigger the recompiles).
CONFIG_GEN := $(GEN_DIR)/config_gen.h
$(CONFIG_GEN): FORCE
	@mkdir -p $(GEN_DIR)
	@{ echo '/* Generated by the Makefile - WP-13 multi-configuration.'; \
           echo ' * Values come from .config (make defconfig / menuconfig) or'; \
           echo ' * command-line CONFIG_X=n overrides. Do not edit. */'; \
           echo '#ifndef OC_CONFIG_GEN_H'; \
           echo '#define OC_CONFIG_GEN_H'; \
           echo '#define OC_CONFIG_NVME        $(if $(filter n,$(CONFIG_NVME)),0,1)'; \
           echo '#define OC_CONFIG_AHCI        $(if $(filter n,$(CONFIG_AHCI)),0,1)'; \
           echo '#define OC_CONFIG_VIRTIO_BLK  $(if $(filter n,$(CONFIG_VIRTIO_BLK)),0,1)'; \
   echo '#define OC_CONFIG_TUI         $(if $(filter y h,$(CONFIG_TUI)),1,0)'; \
   echo '#define OC_CONFIG_TUI_HIDDEN  $(if $(filter h,$(CONFIG_TUI)),1,0)'; \
           echo '#if !OC_CONFIG_NVME'; \
           echo '#define driver_block_nvme_init(a)     ((void)(a))'; \
           echo '#endif'; \
           echo '#if !OC_CONFIG_AHCI'; \
           echo '#define driver_block_ahci_init(a)     ((void)(a))'; \
           echo '#endif'; \
           echo '#if !OC_CONFIG_VIRTIO_BLK'; \
           echo '#define driver_block_virtio_blk_init() ((void)0)'; \
           echo '#endif'; \
           echo '#endif /* OC_CONFIG_GEN_H */'; \
         } > $(CONFIG_GEN).tmp
	@if ! cmp -s $(CONFIG_GEN).tmp $(CONFIG_GEN); then \
           mv -f $(CONFIG_GEN).tmp $(CONFIG_GEN); \
   echo "make: regenerated $$@ (TUI=$(CONFIG_TUI) NVME=$(CONFIG_NVME) AHCI=$(CONFIG_AHCI) VIRTIO_BLK=$(CONFIG_VIRTIO_BLK))"; \
         else rm -f $(CONFIG_GEN).tmp; fi
# the header must exist before ANY object compiles (order-only: it does
# not itself trigger rebuilds - the .d files do that)
$(KERNEL_OBJ) $(STUB_OBJ) $(GRUB_DATA_OBJ): | $(VERSION_GEN) $(CONFIG_GEN)

# WP-i18n-rebase-and-json-tool: the embedded language packs must exist before
# the i18n engine compiles (it references g_i18n_embedded_packs). Order-only,
# like the config header: it does not by itself force rebuilds.
$(BUILD)/core/core_i18n_lang.o: | $(LANG_PACKS_GEN)

# Default goal: bare `make` still builds the kernel ELF (pre-WP-13
# behaviour); the WP-13 full pipeline is `make all` (identical to
# ./build.sh all and .\\build.ps1).
.DEFAULT_GOAL := kernel
.PHONY: all kernel iso src-zip ota reproducible-check run-bios run-uefi run-bios-gui run-uefi-gui run-bios-persist run-uefi-persist shot-bios shot-uefi clean dist userprogs userprogs-check

# ---- WP-13-build_system: unified full pipeline ----
# kernel -> hybrid BIOS+UEFI ISO -> deterministic SRC zip -> OTA package.
# Same entry point as tools/build.sh and build.ps1.
# 3.0.0-WP06g2: `all` now rebuilds the embedded programs first -
# the 06g1 catch-2 gap: `make all` used to ship the STALE
# userprogs_data.h because nothing in the all chain rebuilt it
# (only `make dist` ran userprogs-check).  A changed L1 app now
# always rides the next `make all` ISO.
all: userprogs $(KERNEL_ISO) src-zip ota
	@echo "make all: full pipeline done"
	@echo "  kernel : $(KERNEL)"
	@echo "  ISO    : $(KERNEL_ISO)"
	@echo "  SRC    : $(SRC_ZIP)"
	@echo "  OTA    : $(OTA_PKG)"

# pre-WP-13 `make all` semantics (kernel ELF only).
kernel: $(KERNEL)

# ---- Build rules ----

$(BUILD):
	mkdir -p $(BUILD)

# WP-10-wireless_bluetooth: the wireless/sd driver set compiles at -Os so
# the kernel image stays inside the 0x400000 identity window (the linker
# ASSERT is byte-exact; measured over-run was 8 KiB at -O2).  Same
# per-file-override pattern as the AML -O0 rule below.
$(BUILD)/ocos/drivers/net/drv_net_wireless.o: $(OC_ROOT)/ocos/drivers/net/drv_net_wireless.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@

$(BUILD)/ocos/drivers/net/drv_net_iwlwifi.o: $(OC_ROOT)/ocos/drivers/net/drv_net_iwlwifi.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@

$(BUILD)/ocos/drivers/net/drv_net_rtlwifi.o: $(OC_ROOT)/ocos/drivers/net/drv_net_rtlwifi.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@

$(BUILD)/ocos/drivers/net/drv_net_ath.o: $(OC_ROOT)/ocos/drivers/net/drv_net_ath.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@

$(BUILD)/ocos/drivers/net/drv_net_brcm.o: $(OC_ROOT)/ocos/drivers/net/drv_net_brcm.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@

$(BUILD)/ocos/drivers/storage/drv_storage_sdhci.o: $(OC_ROOT)/ocos/drivers/storage/drv_storage_sdhci.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@

# WP-11c-wired-nics-other: the wired NIC drivers of the package (and the
# tg3 driver it completes) compile at -Os for the same 0x400000
# identity-window reason as the wireless block above: nine chip families
# add ~50 KiB of text at -O2, more than the window has to spare.
WP11C_NET_DRIVERS := drv_net_alx drv_net_atl1 drv_net_atl1c drv_net_atl1e \
                     drv_net_bnx2 drv_net_bnx2x drv_net_sky2 drv_net_atlantic \
                     drv_net_asix drv_net_bcm57xx drv_net_wp11c
# WP-11c-wired-nics-other: the Intel and Realtek wired NIC drivers of WP-11a
# and WP-11b compile at -Os for the same reason (the package's own drivers
# brought the image to within 4 KiB of the window at -O2).  -Os changes code
# generation only; the drivers are the WP-11b-fix5 sources untouched.
WP11C_NET_OS_ALSO := drv_net_e1000e drv_net_e835 drv_net_i40e drv_net_ice \
                     drv_net_igb drv_net_ixgbe drv_net_rtl8139 drv_net_rtl8169
WP11C_NET_DRV_OBJ := $(addprefix $(BUILD)/ocos/drivers/net/, \
                       $(addsuffix .o,$(WP11C_NET_DRIVERS) $(WP11C_NET_OS_ALSO)))
$(WP11C_NET_DRV_OBJ): $(BUILD)/ocos/drivers/net/%.o: $(OC_ROOT)/ocos/drivers/net/%.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@


# C source → object file (with header dependency tracking, BUG-025 FIX)
# WP-10-camera_misc: the camera (JPEG decoder + UVC parser) set compiles
# at -Os for the same codegen-sensitivity reason as the wireless set
# above: -O2 miscompiles a working path (segfault pattern caught by the
# 4:4:4 fixture on the host build), -Os is clean and the decoder is
# not performance-critical (one frame at a time).
$(BUILD)/ocos/drivers/misc/drv_misc_mjpeg.o: $(OC_ROOT)/ocos/drivers/misc/drv_misc_mjpeg.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@

$(BUILD)/ocos/drivers/misc/drv_misc_camera.o: $(OC_ROOT)/ocos/drivers/misc/drv_misc_camera.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@

$(BUILD)/ocos/drivers/misc/drv_misc_camera_uvc.o: $(OC_ROOT)/ocos/drivers/misc/drv_misc_camera_uvc.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@

# WP-10-input_chipset: the AML interpreter is compiled at -O0. It runs
# WP-09b: the ACPI/AML implementation was rewritten from the spec, so the
# old -O0 workaround for the previous interpreter (which crashed in kfree
# under -O2) no longer applies to those files. The new interpreter is
# compiled with the tree's normal flags; if a codegen problem shows up it
# is a real bug in the new code and must be fixed as one, not hidden by
# lowering the optimisation level again.

# WP-runtime-hardening 4.7: the TUI plane (services/tui/src, compiled
# only under CONFIG_TUI=y/h) compiles at -Os so the y/h configurations
# stay inside the 0x400000 identity window - same reason and same
# per-set-override pattern as the wireless set above.  Measured on the
# 28 bodies: -O2 245,313 B of allocated sections vs -Os 198,649 B
# (-46,664 B); the y-state link was 0x440 B over the ASSERT before
# this rule (the tree rides the window edge - the margin was eaten by
# the self-host update-plane growth), and the UI code is not
# performance-critical.  A correctly-pathed PATTERN rule (shorter stem
# than the generic %.o rule below, so it wins for these files only);
# in the n state no services/tui/src object exists, so the rule is
# inert - it cannot change the default build.
$(BUILD)/ocos/services/tui/src/%.o: $(OC_ROOT)/ocos/services/tui/src/%.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(filter-out -O2,$(CFLAGS)) -Os -c $< -o $@

# NOTE (NAK cleanup): two WP-10-tui-native -Os override rules for
# $(BUILD)/tui/tui_dt_editor.o / tui_dt_files.o referenced a root-level
# tui/ directory that never existed in this tree - dead rules whose
# targets never matched a real object (the real objects always compiled
# through the generic -O2 rule below and the link ASSERT held).  They
# are deleted instead of path-updated: the -Os policy for the REAL
# services/tui/src bodies is now the pattern rule above (4.7).

$(BUILD)/%.o: $(OC_ROOT)/%.c | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(CFLAGS) -c $< -o $@

# Assembly source (src/L0/boot/) → object file
$(BUILD)/boot_%.o: $(OC_ROOT)/ocos/kernel/%.S | $(BUILD)
	$(NASM) $(ASFLAGS) $< -o $@

# Assembly source (src/L0/core/arch/x86_64/) → object file
$(BUILD)/core/arch/%.o: $(OC_ROOT)/ocos/kernel/arch/%.S | $(BUILD)
	@mkdir -p $(dir $@)
	$(NASM) $(ASFLAGS) $< -o $@

# Link the kernel ELF in two stages (see WP-10d-pre note above), then
# strip debug info (removes build-machine paths)
$(STUB_OBJ): $(OC_ROOT)/ocos/kernel/core_boot_grubstub.c $(OC_ROOT)/ocos/kernel/core_boot_grubdata.h | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(CFLAGS) -c $< -o $@

# WP-runtime-hardening 4.7: $(USERPROGS_HDR) rides the STAGE-1 link
# prerequisites (FIRST, before $(KERNEL_OBJ)) so the embedded registry
# regenerates before the objects that include it are freshness-checked
# - `make kernel` alone can never link a kernel whose registry lags
# the CONFIG_TUI knob (the .d files spell the header with an absolute
# path, so the USERPROGS_HDR rule is reachable only through an explicit
# relative-name prerequisite like this one).
$(BASE_ELF): $(USERPROGS_HDR) $(KERNEL_OBJ) $(STUB_OBJ) $(OC_ROOT)/ocos/kernel/arch/x86_64/linker.ld | $(BUILD)
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_OBJ) $(STUB_OBJ)
	strip --strip-debug $@

$(GRUB_DATA_C): $(OC_ROOT)/tools/embed_grub.py $(BASE_ELF) \
                $(OC_ROOT)/ocos/kernel/core_boot_grubdata.h | $(BUILD)
	python3 $(OC_ROOT)/tools/embed_grub.py "$(OC_TOOLS)" $(BASE_ELF) $@

$(GRUB_DATA_OBJ): $(GRUB_DATA_C) $(OC_ROOT)/ocos/kernel/core_boot_grubdata.h | $(BUILD)
	@mkdir -p $(dir $@)
	$(OC_CC) $(CFLAGS) -c $< -o $@

# WP06g2: the kernel links the L0 i18n tables - regenerate them
# before the kernel builds (object -MMD deps then ride
# incremental resource changes).
# WP-11b: the variable must be defined BEFORE this rule is read - rule
# prerequisites are expanded at parse time, so the later `:=` left this
# dependency empty and `make all` never regenerated the table (live-caught:
# 76 new keys stayed untranslated in a clean build).  The target is the
# OC_ROOT-absolute path, the same name the object rule depends on, so the
# table is regenerated before core_lib_i18n_data.o compiles, not after it.
L0_I18N_GEN := $(OC_ROOT)/ocos/kernel/core_lib_i18n_data.c
$(KERNEL): $(BASE_ELF) $(GRUB_DATA_OBJ) $(L0_I18N_GEN) $(IME_PHRASE_GEN) $(OC_ROOT)/ocos/kernel/arch/x86_64/linker.ld | $(BUILD)
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_OBJ) $(GRUB_DATA_OBJ)
	strip --strip-debug $@

# BUG-025 FIX: Header dependency tracking (-MMD -MP generates .d files)
-include $(KERNEL_OBJ:.o=.d)

# ---- ISO build (3.0.0-WP05 B5-7: the GRUB chain is GONE) ----
# tools/build_iso.sh now stages the DUAL-FIRMWARE OCBL pair (BIOS
# stage1+core + UEFI PE) and packs through the OCBL ISO packer - the
# same artifact boots under SeaBIOS and OVMF, and the OCBL scanner
# pulls OCOS (this ISO) / OCIRE / foreign loaders from the fleet.
# 3.0.0-WP06g2: $(USERPROGS_HDR) rides the ISO prerequisites so a
# standalone `make iso` can never pack a kernel with stale
# embedded programs either.
$(KERNEL_ISO): $(KERNEL) $(USERPROGS_HDR) $(BUILD)/ocbl/ocbl_bios.bin \
               $(BUILD)/ocbl/ocbl_x64.efi $(BUILD)/ocire/ocire.elf \
               $(BUILD)/ocrmecl/ocrmecl_bios.bin \
               $(BUILD)/ocrmecl/ocrmecl_x64.efi \
               $(VERSION_PARITY) \
               $(OC_ROOT)/tools/build_iso.sh
	mkdir -p $(BUILD)
	BUILD="$(BUILD)" bash $(OC_ROOT)/tools/build_iso.sh

iso: $(KERNEL_ISO)

# ---- /etc config disk (WP-09-fix5) ----
# FAT32 volume mounted at /etc by the kernel; holds /etc/opencube.conf so
# configuration edits survive reboots.  Built from etc/opencube.conf.
ETC_IMG := $(BUILD)/etc.img

# WP-vmware-input-fix: OC_TOOLS is either a `dpkg -x` extraction root (the
# tools live under <root>/usr/bin) or a system install (OC_TOOLS=/usr and
# the tools are in /usr/bin directly). Joining "/usr" + "/usr/bin" gave
# "/usr/usr/bin" and broke the mtools calls on a system toolchain. Pick
# whichever directory actually holds mformat.
MT_BINDIR := $(firstword $(wildcard $(OC_TOOLS)/usr/bin $(OC_TOOLS)/bin))
MT_STAGE  := $(if $(MT_BINDIR),$(MT_BINDIR):,)

# WP-i18n-rebase-and-json-tool: /etc/lang rides this volume too.
# A language pack is DATA, so it belongs on the persistent config volume and
# not inside the kernel image: the image is capped by the linker at 0x400000,
# and a full-coverage pack is ~50 KiB of JSON that would push it over. Living
# here also means `mcopy ru.json e:lang/` from a running system adds a
# language without a rebuild - the "add a file, get a language" promise.
ETC_LANG_SRC := $(wildcard $(OC_ROOT)/etc/lang/*.json)
$(ETC_IMG): $(OC_ROOT)/etc/opencube.conf $(ETC_LANG_SRC) | $(BUILD)
	rm -f $(ETC_IMG)
	truncate -s 32M $(ETC_IMG)
	printf 'drive e: file="%s"\n' "$(abspath $(ETC_IMG))" > $(BUILD)/mtoolsrc
	PATH=$(MT_STAGE)$$PATH MTOOLSRC=$(BUILD)/mtoolsrc mformat -F -v OCS_ETC e:
	@# WP-legacy-tech-debt-cleanup: /etc is a DIRECTORY ON the volume
	@# (the guest's config backend and sshd read /etc/opencube.conf and
	@# /etc/ssh_host_key).  The image used to drop both files at the
	@# VOLUME ROOT (e:opencube.conf), so once the real-root work package
	@# made this volume "/" the guest looked in /etc, found nothing, and
	@# silently created a fresh default config - and sshd fell back to
	@# in-guest RSA generation.  Lay the directory out the way the guest
	@# reads it.
	PATH=$(MT_STAGE)$$PATH MTOOLSRC=$(BUILD)/mtoolsrc mmd e:etc 2>/dev/null || true
	PATH=$(MT_STAGE)$$PATH MTOOLSRC=$(BUILD)/mtoolsrc mcopy $(OC_ROOT)/etc/opencube.conf e:etc/opencube.conf
	@# WP-11b-fix1 (KI-WP11B-14): no SSH host key is shipped on the volume
	@# any more.  K-09 used to drop a key derived from a fixed public seed
	@# into /etc/ssh_host_key so test runs skipped the in-guest keygen; the
	@# guest never read it (it looked in /config/) and, now that sshd
	@# reads /etc/, loading it would hand every installation the same
	@# world-known private host key - the BUG-0075 problem.  sshd generates
	@# the per-installation key on first start and saves it to
	@# /etc/ssh_host_key; tools/host_keygen_etc.py provisions keys on the
	@# host for test volumes that must not pay that first-boot cost.
	@if [ -n "$(ETC_LANG_SRC)" ]; then \
	   IMG=$(abspath $(ETC_IMG)); \
	   PATH=$(MT_STAGE)$$PATH mmd -i $$IMG ::lang 2>/dev/null || true; \
	   for f in $(ETC_LANG_SRC); do \
	     echo "etc.img: + /etc/lang/$$(basename $$f)"; \
	     PATH=$(MT_STAGE)$$PATH mcopy -o -i $$IMG $$f ::lang/$$(basename $$f) || exit 1; \
	   done; \
	   echo "etc.img: /etc/lang entries:"; \
	   PATH=$(MT_STAGE)$$PATH mdir -i $$IMG ::lang; \
	 fi

# ---- QEMU runs ----

# BIOS boot: SeaBIOS loads GRUB from El Torito, GRUB loads kernel.
run-bios: $(KERNEL_ISO) $(ETC_IMG)
	$(QEMU) -L $(QEMU_DATADIR) -L $(SEABIOS_DIR) \
          -m 256M -cdrom $(KERNEL_ISO) -boot d \
          -drive if=ide,format=raw,file=$(ETC_IMG) \
          -no-reboot -display none -serial stdio -monitor none -vga std -snapshot

# UEFI boot: OVMF loads GRUB EFI from El Torito, GRUB loads kernel.
run-uefi: $(KERNEL_ISO) $(ETC_IMG)
	cp $(OVMF_FD) $(BUILD)/OVMF_WORK.fd
	$(QEMU) -L $(QEMU_DATADIR) -L $(SEABIOS_DIR) \
          -m 256M -cdrom $(KERNEL_ISO) -boot d \
          -drive if=ide,format=raw,file=$(ETC_IMG) \
          -no-reboot -display none -serial stdio -monitor none -vga std -snapshot \
          -drive if=pflash,format=raw,file=$(BUILD)/OVMF_WORK.fd

# ---- GUI runs (keyboard input via the QEMU window) ----
# The -display none targets above are headless: there is no graphical window,
# so the PS/2 keyboard has nowhere to send scancodes and ONLY serial input
# works.  Use these GUI targets when you want to type on the keyboard:
# a GTK window opens showing the 800x600 framebuffer and captures keystrokes
# (IRQ1 -> scancode -> queue).  Serial stays on stdio so you can still see
# output and type there too; both feeds share the same input queue.
run-bios-gui: $(KERNEL_ISO) $(ETC_IMG)
	$(QEMU) -L $(QEMU_DATADIR) -L $(SEABIOS_DIR) \
          -m 256M -cdrom $(KERNEL_ISO) -boot d \
          -drive if=ide,format=raw,file=$(ETC_IMG) \
          -no-reboot -display gtk -serial stdio -monitor none -vga std -snapshot

run-uefi-gui: $(KERNEL_ISO) $(ETC_IMG)
	cp $(OVMF_FD) $(BUILD)/OVMF_WORK.fd
	$(QEMU) -L $(QEMU_DATADIR) -L $(SEABIOS_DIR) \
          -m 256M -cdrom $(KERNEL_ISO) -boot d \
          -drive if=ide,format=raw,file=$(ETC_IMG) \
          -no-reboot -display gtk -serial stdio -monitor none -vga std -snapshot \
          -drive if=pflash,format=raw,file=$(BUILD)/OVMF_WORK.fd

# Screenshots: use VNC + monitor screendump, convert PPM→PNG via PIL.
shot-bios: $(KERNEL_ISO)
	python3 $(OC_ROOT)/tools/qemu_shot_vnc.py $(KERNEL_ISO) $(BUILD)/shot-bios.png

shot-uefi: $(KERNEL_ISO)
	cp $(OVMF_FD) $(BUILD)/OVMF_WORK.fd
	python3 $(OC_ROOT)/tools/qemu_shot_vnc.py $(KERNEL_ISO) $(BUILD)/shot-uefi.png uefi

# WP-09-fix5: persistent runs (-snapshot OFF) — edits to /etc/opencube.conf
# are written back to build/etc.img and survive a reboot.
run-bios-persist: $(KERNEL_ISO) $(ETC_IMG)
	$(QEMU) -L $(QEMU_DATADIR) -L $(SEABIOS_DIR) \
          -m 256M -cdrom $(KERNEL_ISO) -boot d \
          -drive if=ide,format=raw,file=$(ETC_IMG) \
          -no-reboot -display none -serial stdio -monitor none -vga std

run-uefi-persist: $(KERNEL_ISO) $(ETC_IMG)
	cp $(OVMF_FD) $(BUILD)/OVMF_WORK.fd
	$(QEMU) -L $(QEMU_DATADIR) -L $(SEABIOS_DIR) \
          -m 256M -cdrom $(KERNEL_ISO) -boot d \
          -drive if=ide,format=raw,file=$(ETC_IMG) \
          -no-reboot -display none -serial stdio -monitor none -vga std \
          -drive if=pflash,format=raw,file=$(BUILD)/OVMF_WORK.fd

clean:
	rm -rf $(BUILD) $(DIST) $(ISO_DIR)/boot/opencube.elf $(GEN_DIR)/grub_boot_data.c

# ---- WP-13-build_system: deterministic source zip ---------------------
# git archive gives byte-stable output for a given commit: entries in
# tree order, mtimes = commit time, permissions from the git index, no
# uid/gid/extra fields.  Heavy non-source trees are excluded by pathspec
# (same exclusion set the release chain uses).  Two builds of the same
# commit produce identical zips.
# 3.0.0-WP00-verify1: archive/ (the ~943 MB history vault that lives in
# the repo tree since the WP00 mainline restore) and trash/ (the retired
# NAK line) are excluded as well - the src zip must ship the working
# tree, not the museum.  A 380 MB "source" zip is a release defect.
SRC_ZIP := $(DIST)/OpenCubeOS-src-$(OC_RELEASE_VERSION).zip
space := $(empty) $(empty)
SRC_EXCLUDE := website/public/downloads website/out website/.next website/node_modules \
               build dist releases .zscripts public/deliverables evidence \
               archive trash \
               website/update.json website/update-v2.json \
               website/public/update.json website/public/update-v2.json \
               website/assets/site-data.js
# WP-all-drivers-datasheet-rebase: exclude the GENERATED release manifests
# from the source zip. They list the SHA256 of the src zip itself, so
# including them makes the archive a fixed point of its own hash - a value
# that cannot exist. The old zips carried the PREVIOUS release's digests for
# exactly this reason, which reads like a verification failure even though
# the published manifests (the copies users actually check against) are
# correct. The manifest set is generated by tools/update_website.sh from
# dist/ and is published on the site; the archive carries the sources.
# #138 (WP-fix-p2-p3-cleanup): release source zips are cut from the
# TAGGED tree ("the delivery assets are re-cut from the tagged tree",
# the g2 promise that regressed at g3: the zip matched HEAD, one commit
# past the tag).  When the version tag exists, archive from it; HEAD is
# only a development fallback and is announced loudly so a pre-tag cut
# can never masquerade as the release asset again.
SRC_REV := $(shell git -C $(OC_ROOT) rev-parse -q --verify "refs/tags/v$(OC_RELEASE_VERSION)" 2>/dev/null || echo HEAD)
# CI GREEN FIX (WP-11a): every `git` invocation below MUST run with
# core.quotePath=false.  Git quotes non-ASCII paths by default when stdout
# is not a tty, so on a GitHub runner `git ls-files` emitted
#   "docs/VMware-\351\252\214\350\257\201\346\270\205\345\215\225.md"
# (quotes and octal escapes part of the string).  That line then went
# through `$$(cat ...)` word-splitting into `git archive -- <pathspec>`,
# where the leading quote is a literal character - so git reported
#   fatal: pathspec '"docs/VMware-\351\252..."' did not match any files
#   make: *** [Makefile:689: src-zip] Error 128
# and the CI `build` job failed on every push while the SAME rule succeeded
# locally, because this workstation has core.quotePath=false set in its git
# config.  Forcing the setting per-invocation makes the rule independent of
# the runner's global config instead of depending on the operator's.
GITQ := git -c core.quotePath=false -C $(OC_ROOT)
src-zip:
	@mkdir -p $(DIST)
	@$(GITQ) ls-files \
           | grep -vE '^($(subst $(space),|,$(SRC_EXCLUDE)))(/|$$)' > $(DIST)/.srclist \
           || true
	@if [ ! -s $(DIST)/.srclist ]; then echo "src-zip: not a git checkout - use 'make dist'" >&2; exit 1; fi
	@if [ "$(SRC_REV)" = "HEAD" ]; then \
	    echo "src-zip: WARNING - tag v$(OC_RELEASE_VERSION) not found, cutting from HEAD (development cut, NOT a release asset)"; \
	else \
	    echo "src-zip: cutting from tag v$(OC_RELEASE_VERSION) ($(SRC_REV))"; \
	    $(GITQ) ls-tree -r --name-only $(SRC_REV) > $(DIST)/.taglist; \
	    grep -Fx -f $(DIST)/.taglist $(DIST)/.srclist > $(DIST)/.srclist.tmp || true; \
	    mv $(DIST)/.srclist.tmp $(DIST)/.srclist; \
	    rm -f $(DIST)/.taglist; \
	fi
	@$(GITQ) archive --format=zip -o $(SRC_ZIP) $(SRC_REV) -- $$(cat $(DIST)/.srclist)
	@rm -f $(DIST)/.srclist
	@# WP-all-drivers-datasheet-rebase: strip the commit id from the zip
	@# comment and pin every entry timestamp. `git archive` writes the commit
	@# SHA into the comment and uses commit times, which made the archive
	@# hash a function of the commit - and the release commit contains the
	@# manifest that declares that hash. That cycle has no fixed point, so
	@# the src asset could never match its published digest. After this the
	@# digest covers names + contents + modes only.
	@python3 $(OC_ROOT)/tools/zip_normalize.py $(SRC_ZIP)
	@echo "src-zip: $(SRC_ZIP) ($$(stat -c%s $(SRC_ZIP)) bytes, normalized)"

# ---- WP-13-build_system: OTA update package ---------------------------
OTA_PKG := $(DIST)/OpenCubeOS-$(OC_RELEASE_VERSION)-update.tar.gz
# v2.0.0: REAL FIX for the 1.0.0 incremental-build trap - `make
# src-zip ota` used to re-ship a stale ISO next to a fresh OTA
# (mixed-kernel package set).  The OTA package now also depends
# on the ISO image, so any kernel change forces BOTH artifacts
# to rebuild together; a stale-ISO + fresh-OTA set is no longer
# producible with the documented targets.
ota: $(KERNEL) $(KERNEL_ISO)
	@mkdir -p $(DIST)
	bash $(OC_ROOT)/tools/make_update_pkg.sh "$(OC_RELEASE_VERSION)" "$(KERNEL)" "$(OTA_PKG)"
	@echo "ota: $(OTA_PKG)"

# ---- WP-13-build_system: reproducibility check ------------------------
# Two clean builds from the same tree; the kernel ELF must be
# byte-identical.  Determinism sources verified: no __DATE__/__TIME__/
# __TIMESTAMP__ macros in the tree, the OCBL ISO packer pins every
# timestamp/GUID/volume-serial (3.0.0-WP05: GRUB is gone, the kernel-
# internal installer payload from embed_grub.py is unchanged and its
# inputs are stable), gcc/ld are deterministic for identical
# inputs+flags, link order is fixed by the wildcard expansion (same
# filesystem), and strip --strip-debug removes the path-bearing
# sections.  SOURCE_DATE_EPOCH is honoured when the caller exports it
# (forwarded to sub-tools that embed timestamps); the ELF itself does
# not need it.
reproducible-check:
	@echo "== reproducible-check: build 1/2 =="
	@$(MAKE) --no-print-directory clean >/dev/null
	@$(MAKE) --no-print-directory kernel >/dev/null
	@sha256sum $(KERNEL)
	@cp $(KERNEL) /tmp/.oc_repro_1.elf
	@echo "== reproducible-check: build 2/2 (clean again) =="
	@$(MAKE) --no-print-directory clean >/dev/null
	@$(MAKE) --no-print-directory kernel >/dev/null
	@if cmp -s /tmp/.oc_repro_1.elf $(KERNEL); then \
           echo "reproducible-check: PASS - ELF byte-identical across two clean builds"; \
           sha256sum $(KERNEL); rm -f /tmp/.oc_repro_1.elf; \
         else \
           echo "reproducible-check: FAIL - ELF differs:"; \
           sha256sum /tmp/.oc_repro_1.elf $(KERNEL); \
           cmp /tmp/.oc_repro_1.elf $(KERNEL) | head -3; \
           rm -f /tmp/.oc_repro_1.elf; exit 1; \
         fi

# ---- WP-13-build_system: config management targets --------------------
.PHONY: defconfig menuconfig
defconfig:
	@{ echo '# Open Cube OS build configuration (WP-13) - defaults'; \
           echo '# Written by make defconfig; edit with make menuconfig'; \
   echo 'CONFIG_TUI=n'; \
           echo 'CONFIG_NVME=y'; \
           echo 'CONFIG_AHCI=y'; \
           echo 'CONFIG_VIRTIO_BLK=y'; \
         } > $(OC_ROOT)/.config
	@echo "defconfig: wrote $(OC_ROOT)/.config (TUI=n, block drivers y)"

menuconfig:
	bash $(OC_ROOT)/tools/oc_menuconfig.sh

# ---- WP-13-build_system: compile cache management ---------------------
OC_CACHE_DIR ?= $(HOME)/.cache/opencube-cc
.PHONY: cache-stats cache-clear
cache-stats:
	@if [ -f $(OC_CACHE_DIR)/STATS ]; then \
           h=$$(awk '/^HIT/{n++}END{print n+0}' $(OC_CACHE_DIR)/STATS); \
           m=$$(awk '/^MISS/{n++}END{print n+0}' $(OC_CACHE_DIR)/STATS); \
           t=$$((h+m)); \
           if [ $$t -gt 0 ]; then pct=$$((100*h/t)); else pct=0; fi; \
           echo "compile cache: $$h hits / $$m misses ($$pct% hit rate)"; \
           echo "entries: $$(ls $(OC_CACHE_DIR)/*.o 2>/dev/null | wc -l)"; \
         else echo "compile cache: no STATS yet (first build populates it)"; fi
cache-clear:
	rm -rf $(OC_CACHE_DIR)
	@echo "compile cache: cleared $(OC_CACHE_DIR)"

# ---- Host test suite (WP-10-tui: closed the 15-command drift gap) ----
# tools/run_host_tests.py extracts each tests/host_*.c build line, remaps
# the WP-10-project_restructure source/include moves, compiles and runs
# the harness. Exit code = number of failed tests. rsa/x509 compile but
# skip their run step (they need openssl-generated external fixtures).
.PHONY: test
test:
	python3 tools/run_host_tests.py

# ---- Embedded-user-program targets (embed chain) ----
# 3.0.0-WP04: full regeneration via tools/gen_userprogs.py - it
# discovers every src/L1/<name>/ app folder (one command = one app =
# one folder; name = folder) plus every legacy flat program with its
# v2.x build mode, builds them all, and emits userprogs_data.h with
# the OC_USERPROGS[] name registry (the execve surface - no name is
# hand-registered in the kernel). nasm/gcc must be on PATH.
# 3.0.0-WP06g2: the IME phrase library regenerates from
# tools/ime_phrases.txt (self-contained: the tone-free pinyin
# composes from svc_display_pinyin_data.c's own single-char table - no pypinyin,
# which broke the clean CI env; polyphonic words carry an explicit
# "word pinyin" pair in the list; the generated .h/.c are committed
# like every generated file so the wildcard build always sees
# them).  Idempotent emit.
IME_PHRASE_GEN := ocos/services/display/src/svc_display_pinyin_phrase_data.c
$(IME_PHRASE_GEN) $(OC_ROOT)/ocos/services/display/interface/svc_display_pinyin_phrase.h: tools/ime_phrases.txt tools/gen_pinyin_phrase.py $(OC_ROOT)/ocos/services/display/src/svc_display_pinyin_data.c
	python3 $(OC_ROOT)/tools/gen_pinyin_phrase.py

# 3.0.0-WP06g2: the L0 i18n tables regenerate from the JSON
# resources (etc/i18n/l0/{en,zh}.json).  The generated file is
# committed like userprogs_data.h, so the KERNEL_C wildcard
# always sees it; this rule keeps it fresh.  Idempotent emit
# (mtime kept when unchanged).
# L0_I18N_GEN is defined next to the kernel rule above (WP-11b).
$(L0_I18N_GEN): $(OC_ROOT)/etc/i18n/l0/en.json $(OC_ROOT)/etc/i18n/l0/zh.json $(OC_ROOT)/tools/gen_l0_i18n.py
	python3 $(OC_ROOT)/tools/gen_l0_i18n.py

l0-i18n: $(L0_I18N_GEN)
	@echo "l0-i18n: $(L0_I18N_GEN) up to date"

# WP-i18n-rebase-and-json-tool: embedded language packs.
# etc/lang/*.json is compiled into the kernel so a shipped language exists on
# a boot with no filesystem; /lang on disk is scanned afterwards by
# i18n_lang_init() and can add or replace a language at runtime. The
# generator VALIDATES every pack (JSON parses, "code" matches the filename,
# "strings" present) and fails the build otherwise, so a malformed pack can
# never ship as a partially-working UI.
LANG_PACKS_GEN := ocos/kernel/core_i18n_lang_data.c
LANG_PACKS_SRC := $(wildcard $(OC_ROOT)/etc/lang/*.json)
$(LANG_PACKS_GEN): $(LANG_PACKS_SRC) $(OC_ROOT)/tools/gen_lang_packs.py
	python3 $(OC_ROOT)/tools/gen_lang_packs.py

lang-packs: $(LANG_PACKS_GEN)
	@echo "lang-packs: $(LANG_PACKS_GEN) up to date"

# 3.0.0-WP06g2: the header is a REAL file target - any L1 source
# (or generator script) newer than it regenerates it; the emit is
# idempotent (byte-compare, mtime kept when unchanged) so an
# up-to-date tree rebuilds NOTHING and incremental kernel builds
# stay fast.
#
# WP-runtime-hardening 4.7: the registry FOLLOWS CONFIG_TUI.  A value
# stamp (cmp-guarded, same discipline as VERSION_GEN/CONFIG_GEN)
# regenerates the header exactly when the knob flips n<->h/y - an
# unchanged value keeps the mtime, so normal incremental builds stay
# quiet.  gen_userprogs.py reads the value from the environment.
TUI_CFG_STAMP := $(BUILD)/.config_tui_stamp
$(TUI_CFG_STAMP): FORCE
	@mkdir -p $(BUILD)
	@echo "$(CONFIG_TUI)" > $(TUI_CFG_STAMP).tmp
	@if ! cmp -s $(TUI_CFG_STAMP).tmp $(TUI_CFG_STAMP); then \
	   mv -f $(TUI_CFG_STAMP).tmp $(TUI_CFG_STAMP); \
   echo "make: CONFIG_TUI stamp -> $(CONFIG_TUI) (registry will follow)"; \
	 else rm -f $(TUI_CFG_STAMP).tmp; fi

$(USERPROGS_HDR): $(USERPROG_SRCS) tools/gen_userprogs.py tools/gen_l1svc_ops.py $(BUILD_C_PY) $(EMBED_PY) $(BUILD_SOLIB_PY) $(TUI_CFG_STAMP)
	CONFIG_TUI=$(CONFIG_TUI) python3 $(OC_ROOT)/tools/gen_userprogs.py

userprogs: $(USERPROGS_HDR)
	@echo "userprogs: $(USERPROGS_HDR) up to date"

# Staleness gate: fail when any userprog source is more than 2 seconds
# newer than the embedded header (2 s slack absorbs fresh-clone mtime
# jitter, where all checkout files share one timestamp). Wired into
# `make dist` so the RELEASE path can never ship stale programs.
userprogs-check:
	@newest_src=$$(ls -t $(USERPROG_SRCS) 2>/dev/null | head -1); \
         if [ -n "$$newest_src" ] && [ -f "$(OC_ROOT)/$(USERPROGS_HDR)" ]; then \
           s=$$(stat -c %Y "$$newest_src"); h=$$(stat -c %Y "$(OC_ROOT)/$(USERPROGS_HDR)"); \
           if [ "$$s" -gt $$((h + 2)) ]; then \
             echo "ERROR: $$newest_src is newer than $(USERPROGS_HDR)."; \
             echo "The embedded user programs are STALE (fix1 int3_user incident class)."; \
             echo "Fix: make userprogs   (needs nasm + gcc on PATH)"; \
             exit 1; \
           fi; \
         fi; echo "userprogs-check: OK"

# ---- Distribution: source zip + ISO ----
dist: userprogs-check $(KERNEL_ISO)
	mkdir -p $(DIST)
	TIMESTAMP=$$(date +%Y%m%d-%H%M%S); \
	SRCZIP=$(DIST)/OpenCubeOS-src-$(OC_RELEASE_VERSION)-$$TIMESTAMP.zip; \
	ISOCOPY=$(DIST)/OpenCubeOS-$(OC_RELEASE_VERSION)-$$TIMESTAMP.iso; \
        (cd $(OC_ROOT) && zip -qr $$SRCZIP . -x "build/*" "dist/*" ".git/*" "tools/push_to_git.py" "releases/*" "website/rw*.sh" "website/build-local.sh" "website/public/downloads/*" "website/out/*" "website/.next/*" "website/node_modules/*" "ocos/kernel/generated/*"); \
	cp $(KERNEL_ISO) $$ISOCOPY; \
	echo "SRC: $$SRCZIP"; \
	echo "ISO: $$ISOCOPY"; \
	sha256sum $$ISOCOPY | tee $$ISOCOPY.sha256

# ---- 3.0.0-WP-01-ocire-core: OCIRE independent recovery kernel ----
include $(OC_ROOT)/ocire/ocire.mk

# ---- 3.0.0-WP-05-ocbl: OCBL boot loader (the GRUB replacement) ----
include $(OC_ROOT)/ocbl/ocbl.mk

# 3.0.0-WP06a-ocse: the OCSE install-environment kernel (vendored
# from tag v1.0.0; see ocse/VENDORING.md). Independent of the OCOS tree.
include $(OC_ROOT)/ocse/ocse.mk

# 3.0.0-WP-runtime-hardening-and-experience-rebase: OCRMECL - the
# boot compatibility layer that runs BEFORE OCBL on both firmware
# tracks (the BIOS El Torito composite embeds ocbl_bios.bin; the UEFI
# BOOTX64.EFI is the OCRMECL PE).  Included AFTER ocbl.mk because the
# BIOS composite consumes $(BUILD)/ocbl/ocbl_bios.bin.
include $(OC_ROOT)/ocrmecl/ocrmmecl.mk

# WP-runtime-hardening 4.3: the STRICT QEMU boot matrix - the only
# accepted proof the chain needs none of QEMU's default-mode nanny
# behaviors.  Boots build/opencube.iso on BOTH firmware tracks under
#   -cpu qemu64,enforce -machine vmport=off -boot strict=on
# and requires the full OCRMECL -> OCBL -> kernel -> ush chain.
.PHONY: test-strict test-vmware-sim
test-strict: iso
	bash tools/test_strict.sh

# ---- WP-vmware-hardware-compat-and-boot-closure 4.2 ----
# VMware-simulation acceptance bench. QEMU is forgiving where the field
# hypervisor is strict (legacy VGA inside a reserved E820 hole, IDE DMA,
# HPET-driven clocks). This target pins the guest shape from the field .vmx:
# q35 + IDE disk/cdrom + HPET + single vCPU + 256 MB + e1000, TCG only.
# The disk image is created on first use so the install path can be exercised.
VMWARE_SIM_DISK := $(BUILD)/vmware-sim-disk.img
$(VMWARE_SIM_DISK):
	@mkdir -p $(BUILD)
	@truncate -s 2G $@
	@echo "test-vmware-sim: created $@ (2 GiB raw)"

test-vmware-sim: iso $(VMWARE_SIM_DISK)
	bash tools/test_vmware_sim.sh

# Same bench but booting the installed disk instead of the ISO - the
# OCSE->reboot->disk-boot loop the field report calls "bricked".
test-vmware-sim-disk: $(VMWARE_SIM_DISK)
	bash tools/test_vmware_sim.sh \
		ISO=$${ISO:-$(BUILD)/opencube.iso} \
		SERIAL=$(BUILD)/vmware-sim-disk-serial.log \
		EXTRA_QEMU_ARGS="-boot c -cdrom /dev/null"

endif # ARCH dispatch

# ---- WP-14-docs_release: documentation data generation ----
# generate_api_docs(): extracts the real command table (runtime capture),
# the L1 interface table (surface headers) and source statistics into
# docs/data/*.json.  HELP_CAPTURE points at a `help -a` runtime capture
# (see evidence/help_a_runtime.txt; regenerate with tools/gen_api_docs.py
# --qemu build/opencube.iso).
api-docs:
	python3 $(OC_ROOT)/tools/gen_api_docs.py --help-capture $(OC_ROOT)/evidence/help_a_runtime.txt \
		--l1-registry $(OC_ROOT)/evidence/help_a_runtime.txt

# ---- WP-11b-fix3: the Chinese mirrors of the root documents ----------
# docs/zh/root/*.md are generated from the root files through the
# translation memory tools/docs/zh_root_tm.json (KI-WP11B-29: the
# hand-maintained mirrors went stale).  Run after editing a root document
# or the memory; the release flow runs it too (tools/build_release.sh
# step 5).  Coverage per document: docs/zh/root/.zh-mirror-report.txt.
zh-docs:
	python3 $(OC_ROOT)/tools/docs/gen_zh_root.py
