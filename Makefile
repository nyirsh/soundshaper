# SoundShaper for its four consoles, as vitals builds and runs its own (github.com/nyirsh/vitals):
#   make                  every app: psv/build/soundshaper.vpk, ps3/build/soundshaper.pkg, ps4/build/soundshaper-ps4.pkg and
#                         ps5/build/soundshaper-ps5.zip
#   make psv, make ps3    that one: the Vita's with VitaSDK on this machine ($VITASDK), the PS3's in the vitals-ps3-sdk Docker image
#                         (nyirsh/vitals-ps3-sdk, which docker pulls the first time)
#   make ps4              the PS4's, in the vitals-ps4-sdk Docker image (nyirsh/vitals-ps4-sdk)
#   make ps5              the PS5's, in the vitals-ps5-sdk Docker image (nyirsh/vitals-ps5-sdk)
#   make preview          the PS4's screens on this machine (build/soundshaper-preview, tests/preview_main.c), after make ps4
#   make host             the patcher on this machine, for testing (build/soundshaper-host, tests/host_main.c); HOST_PS3=1 or
#                         HOST_PS4=1 as that console's build applies mods
#   make test             the host tests (tests/): the patcher built as each console's, the server's config file, the tools
#   make clean            removes every build
# With a console and a command, the command runs on that console, over FTP (psv/tools/vita_comms.py, ps3/tools/ps3_comms.py,
# ps4/tools/ps4_comms.py, ps5/tools/ps5_comms.py):
#   make psv upload-app   builds the app and puts it on the console, for VitaShell or the Package Manager to install
#   make ps3 mods         puts the repository's mods for that console in its mods folder (MODS="a b" for only those)
#   make psv status       SoundShaper's config.json, mods folder, and what is installed for each copy of the game
#   make ps3 fetch        config.json and each copy's mods.json into fetched/<console>/
#   make ps3 screenshot   the running app's screen into fetched/<console>/ (on the Vita, the newest PS + START one); not on the PS4 and PS5
#   make ps3 reboot       the PS3 only, through webMAN MOD
# Without a console, a command runs on every one (make status). The consoles are VITA_HOST, PS3_HOST, PS4_HOST and PS5_HOST in .env
# (cp .env.example .env).
# DOCKER= (PS4_DOCKER= for the PS4, PS5_DOCKER= for the PS5) runs the build commands right here instead (in CI, which is in the image already), and IMAGE=
# (PS4_IMAGE=, PS5_IMAGE=) picks another image.

IMAGE ?= nyirsh/vitals-ps3-sdk:latest
DOCKER ?= docker run --rm -v "$(CURDIR)":/src -w /src $(IMAGE) bash -c
PS3_ENV = source /opt/ps3dk-src/scripts/env.sh >/dev/null
PS3_TOOLCHAIN = /opt/ps3dk-src/cmake/ps3-ppu-toolchain.cmake
PS4_IMAGE ?= nyirsh/vitals-ps4-sdk:openorbis-v0.5.4
PS4_DOCKER ?= docker run --rm -v "$(CURDIR)":/src -w /src $(PS4_IMAGE) bash -c
PS5_IMAGE ?= nyirsh/vitals-ps5-sdk:payload-sdk-v0.50
PS5_DOCKER ?= docker run --rm -v "$(CURDIR)":/src -w /src --entrypoint bash $(PS5_IMAGE) -c
HOST_PS3 ?= 0
HOST_PS4 ?= 0
MODS ?=

CONSOLES := psv ps3 ps4 ps5
COMMANDS := upload-app mods status fetch screenshot reboot
CHOSEN := $(filter $(CONSOLES),$(MAKECMDGOALS))
TARGETS := $(or $(CHOSEN),$(CONSOLES))
ACTIONS := $(filter $(COMMANDS),$(MAKECMDGOALS))
COMMS_psv = python3 psv/tools/vita_comms.py
COMMS_ps3 = python3 ps3/tools/ps3_comms.py
COMMS_ps4 = python3 ps4/tools/ps4_comms.py
COMMS_ps5 = python3 ps5/tools/ps5_comms.py

ifneq ($(filter reboot,$(ACTIONS)),)
ifneq ($(TARGETS),ps3)
$(error reboot is the PS3's only: make ps3 reboot)
endif
endif
ifneq ($(filter screenshot,$(ACTIONS)),)
ifneq ($(filter ps4 ps5,$(CHOSEN)),)
$(error the PS4 and the PS5 take their own screenshots: with SHARE, or the Create button)
endif
TARGETS := $(filter-out ps4 ps5,$(TARGETS))
endif

all: $(CONSOLES)

# A console named alone is built; with a command, the command is what runs
psv:
	$(if $(ACTIONS),@:,$(MAKE) build-psv)

ps3:
	$(if $(ACTIONS),@:,$(MAKE) build-ps3)

ps4:
	$(if $(ACTIONS),@:,$(MAKE) build-ps4)

ps5:
	$(if $(ACTIONS),@:,$(MAKE) build-ps5)

build-psv:
	cmake -S psv -B psv/build && cmake --build psv/build

# The package's rule doesn't see ps3/pkg/files change: without the old package, it's made again
build-ps3:
	rm -f ps3/build/soundshaper.pkg ps3/build/soundshaper.gnpdrm.pkg
	$(DOCKER) '$(PS3_ENV) && cmake -Wno-deprecated -G Ninja -S ps3 -B ps3/build -DCMAKE_TOOLCHAIN_FILE=$(PS3_TOOLCHAIN) && cmake --build ps3/build'

build-ps4:
	$(PS4_DOCKER) 'cmake -G Ninja -S ps4 -B ps4/build -DCMAKE_TOOLCHAIN_FILE="$$PWD/ps4/toolchain.cmake" && cmake --build ps4/build'

build-ps5:
	$(PS5_DOCKER) 'cmake -G Ninja -S ps5 -B ps5/build && cmake --build ps5/build'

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
	$(CC) $(HOST_CFLAGS) $(if $(filter 1,$(HOST_PS3)),-DSOUNDSHAPER_PS3) $(if $(filter 1,$(HOST_PS4)),-DSOUNDSHAPER_PS4) tests/host_main.c $(SHARED_SRC) -lz -o build/soundshaper-host

# The patcher must build as every console's app builds it; the config and archive tests run; the tools must at least compile
test:
	mkdir -p build/tests
	$(CC) $(HOST_CFLAGS) tests/host_main.c $(SHARED_SRC) -lz -o build/tests/soundshaper-host-psv
	$(CC) $(HOST_CFLAGS) -DSOUNDSHAPER_PS3 tests/host_main.c $(SHARED_SRC) -lz -o build/tests/soundshaper-host-ps3
	$(CC) $(HOST_CFLAGS) -DSOUNDSHAPER_PS4 tests/host_main.c $(SHARED_SRC) -lz -o build/tests/soundshaper-host-ps4
	$(CC) $(HOST_CFLAGS) tests/psarc_test.c $(SHARED_SRC) -lz -o build/tests/psarc_test
	build/tests/psarc_test build/tests
	$(CC) $(HOST_CFLAGS) -DSOUNDSHAPER_PS4 tests/psarc_test.c $(SHARED_SRC) -lz -o build/tests/psarc_test-ps4
	build/tests/psarc_test-ps4 build/tests
	$(CC) $(HOST_CFLAGS) tests/config_test.c $(SHARED_SRC) shared/src/server.c -lz -o build/tests/config_test
	build/tests/config_test build/tests
	python3 -m py_compile shared/tools/console_ftp.py psv/tools/vita_comms.py ps3/tools/ps3_comms.py ps4/tools/ps4_comms.py ps5/tools/ps5_comms.py tools/release.py

# app.c's main is the preview's to call. stb is what the PS4's build uses: stb_image from its downloads, stb_truetype from its SDK
PREVIEW_CFLAGS = -O2 -Wall -std=gnu11 -DSOUNDSHAPER_PS4 -DFONT_PATH='"$(CURDIR)/ps4/pkg/font.ttf"' -Ips4/src -Ishared/app -Ishared/src \
	-Ips4/build/deps/stb -Ips4/build/stb
preview:
	@test -f ps4/build/stb/stb_truetype.h || { echo 'make ps4 first'; exit 1; }
	mkdir -p build
	cmake -DFROM=shared/art/start-screen.png -DTO=build/start_screen.h -P shared/embed.cmake
	cmake -DFROM=shared/art/header-logo.png -DTO=build/header_logo.h -P shared/embed.cmake
	$(CC) $(PREVIEW_CFLAGS) -Ibuild -Dmain=app_main -c shared/app/app.c -o build/preview-app.o
	$(CC) $(PREVIEW_CFLAGS) tests/preview_main.c build/preview-app.o ps4/src/canvas_ps4.c ps4/src/text_ps4.c $(SHARED_SRC) \
		shared/src/server.c -lz -lm -o build/soundshaper-preview

clean:
	rm -rf psv/build ps3/build ps4/build ps5/build build

.PHONY: all $(CONSOLES) build-psv build-ps3 build-ps4 build-ps5 $(COMMANDS) host preview test clean
