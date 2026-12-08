#
# Makefile: builds zynq-boot, the loader, in the builder image; installs
# podman and makes the Python environment of bootgen
#
# Copyright (c) 2026 Milosch Meriac <meriac@bitqan.ae>
#    developed at Bitqan Systems Design (bitqan.ae)
#         From Idea to Manufacturable Product
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
# SPDX-License-Identifier: Apache-2.0
#
# The loader is built for a design: PS7_INIT names the ps7_init.tcl Vivado
# wrote for it. The targets, all from the repository's root:
#
#   make depend                      the Ubuntu packages this computer needs
#                                    that are missing, installed with sudo
#                                    apt: podman, and what the environment
#                                    is made with
#   make venv                        the Python environment .venv, with
#                                    bootgen.py on its PATH
#   make boot BOARD=<board> PS7_INIT=<file>  the loader for the board,
#                                    target/zynq-boot/boards/<board>/board.h,
#                                    build/boot/boot.bin; there is no default
#                                    board
#   DIAG=1                           the diagnostics build, in build/boot-diag
#   BUILD_ROOT=<dir>                 another build directory than build
#   make clean                       deletes build/
#   BUILDER_IMAGE=<image>            the builder image make boot runs in
#
# make boot runs in the builder image (ZeSDR-builder), a container with
# Arm's arm-none-eabi toolchain and tclsh: on the computer, make runs again
# in a container of it with the same goals and command-line variables, as
# the computer's user, the tree, git's common directory, PS7_INIT's
# directory and BUILD_ROOT bound at their own paths. A repository above
# calls make boot with make -C and its build directory as BUILD_ROOT; one
# that runs in the image already (ZESDR_BUILDER set) is not sent into
# another.

# The Ubuntu packages of this computer: podman and uidmap, which run the
# builder image, and what the environment is made with. The cross
# compiler, newlib and tclsh are the image's.
PACKAGES := podman uidmap python3-venv make git

# dpkg-query tells the installed packages; empty on a computer without it.
DPKG_QUERY := $(shell command -v dpkg-query 2>/dev/null)
MISSING     = $(strip $(foreach p,$(PACKAGES),$(if $(filter installed,\
              $(shell dpkg-query -W -f='$${Status}\n' $(p) 2>/dev/null)),,$(p))))

# The environment: one, in the root of this checkout, or the one VENV
# names. Its tools are relative links in its bin directory, on PATH while it
# is active.
VENV       ?= .venv
VENV_LINKS := host/bootgen/bootgen.py
VENV_TOOLS := $(addprefix $(VENV)/bin/,$(notdir $(VENV_LINKS)))

BUILD_ROOT ?= build

# make boot names its board and its design, refused before anything runs
# (ARCH-126): on the computer before the image is started, as in it.
BOARDS := $(sort $(patsubst target/zynq-boot/boards/%/board.h,%,$(wildcard target/zynq-boot/boards/*/board.h)))
ifneq ($(filter boot,$(MAKECMDGOALS)),)
ifeq ($(and $(filter 1,$(words $(BOARD))),$(filter $(BOARDS),$(BOARD))),)
$(error name the board: make boot BOARD=<board>, one of: $(BOARDS))
endif
ifeq ($(and $(filter 1,$(words $(PS7_INIT))),$(wildcard $(PS7_INIT))),)
$(error PS7_INIT names no ps7_init.tcl: give the design's, make boot PS7_INIT=<file>)
endif
endif

# The builder image, and make boot sent into it from the computer: the goal,
# make's own flags (BUILDER_FLAGS), the variables given on the command line,
# and those of BUILDER_SETTINGS given in the environment; nothing else of this
# file read, and nothing else of the environment passed. A terminal is the
# container's where make has one. In the container make runs under a shell
# (BUILDER_STOP) that passes INT, Ctrl-C, and TERM on to it as TERM, on which
# make ends the jobs under way, with or without a terminal, and exits with
# make's status. Bound at their own paths: this tree, git's common directory
# and BUILD_ROOT, and PS7_INIT's directory read-only; a path that podman's
# --volume cannot take (a space, a colon) is refused.
BUILDER_IMAGE ?= ghcr.io/zesdr/zesdr-builder:0.4@sha256:5cff6e088a385afae22d17cf77225261f287cb33e23b7896e6a29abd3c587b61
BUILDER_SETTINGS := BOARD PS7_INIT DIAG BUILD_ROOT
ifneq ($(if $(ZESDR_BUILDER),,$(filter boot,$(MAKECMDGOALS))),)
ifneq ($(filter-out boot,$(MAKECMDGOALS)),)
$(error make $(filter-out boot,$(MAKECMDGOALS)) runs on the computer and boot in the builder image: give them to make apart)
endif
BUILDER_GIT   := $(shell git rev-parse --path-format=absolute --git-common-dir)
BUILDER_PATHS := $(CURDIR) $(BUILDER_GIT) $(BUILD_ROOT) $(PS7_INIT)
ifneq ($(or $(findstring :,$(BUILDER_PATHS)),$(word 2,$(CURDIR)),$(word 2,$(BUILD_ROOT)),$(word 2,$(PS7_INIT))),)
$(error a path for the builder image holds a space or a colon, which podman cannot bind: $(BUILDER_PATHS))
endif
BUILDER_BINDS := $(foreach d,$(sort $(CURDIR) $(BUILDER_GIT) $(abspath $(BUILD_ROOT))),--volume $(d):$(d)) \
                 $(if $(PS7_INIT),--volume $(abspath $(dir $(PS7_INIT))):$(abspath $(dir $(PS7_INIT))):ro)
BUILDER_PASSED = $(or $(filter command line,$(origin $(1))),$(and $(filter $(1),$(BUILDER_SETTINGS)),$(filter environment,$(origin $(1)))))
BUILDER_VARS  := $(strip $(foreach v,$(sort $(.VARIABLES)),$(if $(call BUILDER_PASSED,$(v)),'$(v)=$(subst ','\'',$($(v)))')))
BUILDER_FLAGS  = $(if $(filter-out -%,$(firstword $(MAKEFLAGS))),-$(firstword $(MAKEFLAGS))) $(filter -j% -l%,$(MAKEFLAGS))
BUILDER_TTY   := $(if $(shell [ -t 0 ] && echo terminal),--interactive --tty)
BUILDER_STOP  := trap "kill -TERM \$$pid 2>/dev/null" INT TERM; make "$$@" & pid=$$!; \
                 wait $$pid; trap - INT TERM; wait $$pid

.PHONY: boot
boot:
	+mkdir -p $(BUILD_ROOT)
	+podman run --rm $(BUILDER_TTY) --network host --userns=keep-id --env HOME=/tmp \
	    $(BUILDER_BINDS) --workdir $(CURDIR) \
	    $(BUILDER_IMAGE) sh -c '$(BUILDER_STOP)' sh \
	    --no-print-directory $(strip $(BUILDER_FLAGS)) boot $(BUILDER_VARS)
else
BOOT_DIR    = $(BUILD_ROOT)/boot$(if $(filter 1,$(DIAG)),-diag)
ZYNQ_BOOT  := target/zynq-boot
# $(MAKE) in the recipes themselves, so that make -n shows the loader's too.
BOOT_ARGS   = --no-print-directory -C $(ZYNQ_BOOT) PS7_INIT=$(abspath $(PS7_INIT)) \
              BUILD=$(abspath $(BOOT_DIR))$(if $(filter 1,$(DIAG)), DIAG=1)

.PHONY: depend venv boot clean

# The missing packages, installed by apt as root for the person who runs it:
# sudo asks for their password. Nothing to do when every one is installed.
depend:
	$(if $(DPKG_QUERY),$(if $(MISSING),sudo apt install --no-install-recommends $(MISSING),@echo "every Ubuntu package the build needs is installed" >&2),@echo "no dpkg-query: install these packages by hand: $(PACKAGES)" >&2; exit 1)

# The environment, brought up to date with requirements.txt by its own pip;
# made when missing, never refreshed by another target.
$(VENV):
	test -d $@ || python3 -m venv $@
	$@/bin/pip install -q -r requirements.txt
	touch $@

venv:
	$(MAKE) --no-print-directory -B $(VENV)
	$(MAKE) --no-print-directory $(VENV_TOOLS)

$(VENV_TOOLS): $(VENV)/bin/%: | $(VENV)
	ln -sfr $(filter %/$*,$(VENV_LINKS)) $@

# A note when the requirements changed since the environment was made.
ifneq ($(wildcard $(VENV)),)
ifneq ($(shell test requirements.txt -nt $(VENV) && echo newer),)
$(warning requirements.txt changed since $(VENV) was made: 'make venv' updates it)
endif
endif

boot:
	$(MAKE) $(BOOT_ARGS)

clean:
	rm -rf build

endif
