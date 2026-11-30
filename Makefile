# SoundShaper for both consoles, as vitals builds and runs its two (github.com/nyirsh/vitals):
#   make                  both apps: psv/build/soundshaper.vpk and ps3/build/soundshaper.pkg
#   make psv, make ps3    that one: the Vita's with VitaSDK on this machine ($VITASDK), the PS3's in the vitals-ps3-sdk Docker image
#                         (nyirsh/vitals-ps3-sdk, which docker pulls the first time)
#   make host             the patcher on this machine, for testing (build/soundshaper-host, tests/host_main.c); HOST_PS3=1 as the
#                         PS3's build applies mods
#   make test             the host tests (tests/): the patcher built as each console's, the server's config file, the tools
#   make clean            removes every build
# With a console and a command, the command runs on that console, over FTP (psv/tools/vita_comms.py, ps3/tools/ps3_comms.py):
#   make psv upload-app   builds the app and puts it on the console, for VitaShell or the Package Manager to install
#   make ps3 mods         puts the repository's mods for that console in its mods folder (MODS="a b" for only those)
#   make psv status       SoundShaper's config.json, mods folder, and what is installed for each copy of the game
#   make ps3 fetch        config.json and each copy's mods.json into fetched/<console>/
#   make ps3 screenshot   the running app's screen into fetched/<console>/ (on the Vita, the newest PS + START one)
#   make ps3 reboot       the PS3 only, through webMAN MOD
# Without a console, a command runs on both (make status). The consoles are VITA_HOST and PS3_HOST in .env (cp .env.example .env).
# DOCKER= runs the PS3's build commands right here instead (in CI, which is in the image already), and IMAGE= picks another image.

IMAGE ?= nyirsh/vitals-ps3-sdk:latest
DOCKER ?= docker run --rm -v "$(CURDIR)":/src -w /src $(IMAGE) bash -c
PS3_ENV = source /opt/ps3dk-src/scripts/env.sh >/dev/null
PS3_TOOLCHAIN = /opt/ps3dk-src/cmake/ps3-ppu-toolchain.cmake
HOST_PS3 ?= 0
MODS ?=

CONSOLES := psv ps3
COMMANDS := upload-app mods status fetch screenshot reboot
CHOSEN := $(filter $(CONSOLES),$(MAKECMDGOALS))
TARGETS := $(or $(CHOSEN),$(CONSOLES))
ACTIONS := $(filter $(COMMANDS),$(MAKECMDGOALS))
COMMS_psv = python3 psv/tools/vita_comms.py
COMMS_ps3 = python3 ps3/tools/ps3_comms.py

ifneq ($(filter reboot,$(ACTIONS)),)
ifneq ($(TARGETS),ps3)
$(error reboot is the PS3's only: make ps3 reboot)
endif
endif

all: $(CONSOLES)

# A console named alone is built; with a command, the command is what runs
psv:
	$(if $(ACTIONS),@:,$(MAKE) build-psv)

ps3:
	$(if $(ACTIONS),@:,$(MAKE) build-ps3)

build-psv:
	cmake -S psv -B psv/build && cmake --build psv/build

# The package's rule doesn't see ps3/pkg/files change: without the old package, it's made again
build-ps3:
	rm -f ps3/build/soundshaper.pkg ps3/build/soundshaper.gnpdrm.pkg
	$(DOCKER) '$(PS3_ENV) && cmake -Wno-deprecated -G Ninja -S ps3 -B ps3/build -DCMAKE_TOOLCHAIN_FILE=$(PS3_TOOLCHAIN) && cmake --build ps3/build'

upload-app: $(addprefix build-,$(TARGETS))
	$(foreach console,$(TARGETS),$(COMMS_$(console)) app &&) true

mods status fetch screenshot reboot:
	$(foreach console,$(TARGETS),$(COMMS_$(console)) $@ $(if $(filter mods,$@),$(MODS)) &&) true

SHARED_SRC = shared/src/common.c shared/src/edits.c shared/src/json.c shared/src/md5.c shared/src/mods.c shared/src/psarc.c \
	shared/src/sha256.c shared/src/zip.c
CC ?= cc
HOST_CFLAGS = -O2 -Wall -std=gnu99 -Ishared/src

host:
	mkdir -p build
	$(CC) $(HOST_CFLAGS) $(if $(filter 1,$(HOST_PS3)),-DSOUNDSHAPER_PS3) tests/host_main.c $(SHARED_SRC) -lz -o build/soundshaper-host

# The patcher must build as both consoles' apps build it; the config test runs; the tools must at least compile
test:
	mkdir -p build/tests
	$(CC) $(HOST_CFLAGS) tests/host_main.c $(SHARED_SRC) -lz -o build/tests/soundshaper-host-psv
	$(CC) $(HOST_CFLAGS) -DSOUNDSHAPER_PS3 tests/host_main.c $(SHARED_SRC) -lz -o build/tests/soundshaper-host-ps3
	$(CC) $(HOST_CFLAGS) tests/config_test.c $(SHARED_SRC) shared/src/server.c -lz -o build/tests/config_test
	build/tests/config_test build/tests
	python3 -m py_compile shared/tools/console_ftp.py psv/tools/vita_comms.py ps3/tools/ps3_comms.py tools/release.py

clean:
	rm -rf psv/build ps3/build build

.PHONY: all $(CONSOLES) build-psv build-ps3 $(COMMANDS) host test clean
