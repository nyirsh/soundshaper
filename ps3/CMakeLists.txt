# SoundShaper for the PS3: the shared app (../shared) on the PS3's part of it (src/), as a .pkg. Built in the vitals-ps3-sdk Docker
# image (github.com/nyirsh/vitals-ps3-sdk), as the root Makefile runs it: make ps3
cmake_minimum_required(VERSION 3.20)
project(soundshaper-ps3 C)

include(ps3-self)

# The version both consoles' apps have, ../VERSION: SOUNDSHAPER_VERSION ("1.41") and SOUNDSHAPER_APP_VERSION, PARAM.SFO's ("01.41")
include(${CMAKE_CURRENT_SOURCE_DIR}/../version.cmake)
set(SOUNDSHAPER_TITLE_ID "SSHP00001")
set(SOUNDSHAPER_CONTENT_ID "UP0001-${SOUNDSHAPER_TITLE_ID}_00-SOUNDSHAPERMODS0")

# What the PS3's SDK does not have, downloaded and checked (dependencies.cmake): zlib, which the Vita's SDK has, for the game's
# archives and the server's zips; and stb_image, for the mods' screenshots
include(${CMAKE_CURRENT_SOURCE_DIR}/dependencies.cmake)

set(SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../shared)

add_library(zlib STATIC
  ${ZLIB_DIR}/adler32.c ${ZLIB_DIR}/crc32.c ${ZLIB_DIR}/deflate.c ${ZLIB_DIR}/inffast.c ${ZLIB_DIR}/inflate.c
  ${ZLIB_DIR}/inftrees.c ${ZLIB_DIR}/trees.c ${ZLIB_DIR}/zutil.c ${ZLIB_DIR}/compress.c ${ZLIB_DIR}/uncompr.c)
target_include_directories(zlib PUBLIC ${ZLIB_DIR})
target_compile_options(zlib PRIVATE -O2)

# The screen SoundShaper adds to the game's own first ones, in the app itself
include(${CMAKE_CURRENT_SOURCE_DIR}/../shared/embed.cmake)
embed(${SHARED}/art/start-screen.png ${CMAKE_CURRENT_BINARY_DIR}/start_screen.h)
embed(${SHARED}/art/header-logo.png ${CMAKE_CURRENT_BINARY_DIR}/header_logo.h)

add_executable(soundshaper
  # The app, the same on the Vita (../shared)
  ${SHARED}/app/app.c
  ${SHARED}/src/common.c
  ${SHARED}/src/md5.c
  ${SHARED}/src/psarc.c
  ${SHARED}/src/edits.c
  ${SHARED}/src/mods.c
  ${SHARED}/src/json.c
  ${SHARED}/src/sha256.c
  ${SHARED}/src/zip.c
  ${SHARED}/src/server.c
  # The PS3's part of it (platform.h, text.h, http.h)
  src/platform_ps3.c
  src/text_ps3.c
  src/http_ps3.c)
target_include_directories(soundshaper PRIVATE ${CMAKE_CURRENT_BINARY_DIR} src ${SHARED}/app ${SHARED}/src ${STB_DIR})
target_compile_features(soundshaper PRIVATE c_std_11)
# Optimised: the PPU is in order, and the screen is drawn in software
target_compile_options(soundshaper PRIVATE -O2 -Wall)
target_compile_definitions(soundshaper PRIVATE SOUNDSHAPER_PS3 SOUNDSHAPER_VERSION="${SOUNDSHAPER_VERSION}")
target_link_libraries(soundshaper PRIVATE
  zlib
  http_stub ssl_stub netctl_stub net_stub fontFT_stub font_stub fs_stub sysmodule_stub io_stub
  gcm_sys rsx io sysutil rt lv2 m)

ps3_add_self(soundshaper)
configure_file(pkg/sfo.xml.in "${CMAKE_CURRENT_BINARY_DIR}/sfo.xml" @ONLY)
ps3_add_pkg(soundshaper
  TITLE "SoundShaper"
  CONTENTID "${SOUNDSHAPER_CONTENT_ID}"
  ICON "${CMAKE_CURRENT_SOURCE_DIR}/pkg/ICON0.PNG"
  SFOXML "${CMAKE_CURRENT_BINARY_DIR}/sfo.xml"
  # What else the package has beside USRDIR: PIC1.PNG, the XMB's background behind the app (1920x1080), and PIC0.PNG
  # (PIC2.PNG on a 4:3 screen), the app's name over it. The
  # package's rule doesn't see these change, so the root Makefile deletes the package before each build
  PKGFILES "${CMAKE_CURRENT_SOURCE_DIR}/pkg/files")
