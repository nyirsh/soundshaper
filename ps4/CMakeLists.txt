# SoundShaper for the PS4: the shared app (../shared) on the PS4's part of it (src/), as a .pkg. Built in
# the vitals-ps4-sdk Docker image, as the root Makefile runs it: make ps4
cmake_minimum_required(VERSION 3.20)
project(soundshaper-ps4 C)

# The version every console's app has, ../VERSION
include(${CMAKE_CURRENT_SOURCE_DIR}/../version.cmake)
set(TITLE_ID "SSHP00001")
set(CONTENT_ID "UP0001-${TITLE_ID}_00-SOUNDSHAPERMODS0")

# zlib and stb_image, pinned and checked, the same as the PS3's
include(${CMAKE_CURRENT_SOURCE_DIR}/../ps3/dependencies.cmake)

set(SDK "$ENV{OO_PS4_TOOLCHAIN}")
set(SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../shared)

# The screen SoundShaper adds to the game's own first ones, in the app itself
include(${CMAKE_CURRENT_SOURCE_DIR}/../shared/embed.cmake)
embed(${SHARED}/art/start-screen.png ${CMAKE_CURRENT_BINARY_DIR}/start_screen.h)
embed(${SHARED}/art/header-logo.png ${CMAKE_CURRENT_BINARY_DIR}/header_logo.h)

# Everything the app is made of, linked by hand below, as OpenOrbis' samples are
add_library(app STATIC
  ${ZLIB_DIR}/adler32.c ${ZLIB_DIR}/crc32.c ${ZLIB_DIR}/deflate.c ${ZLIB_DIR}/inffast.c ${ZLIB_DIR}/inflate.c
  ${ZLIB_DIR}/inftrees.c ${ZLIB_DIR}/trees.c ${ZLIB_DIR}/zutil.c ${ZLIB_DIR}/compress.c ${ZLIB_DIR}/uncompr.c
  # The app, the same on every console (../shared)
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
  # The PS4's part of it (platform.h, text.h, http.h)
  src/platform_ps4.c
  src/canvas_ps4.c
  src/text_ps4.c
  src/http_ps4.c)
target_include_directories(app PRIVATE ${CMAKE_CURRENT_BINARY_DIR} src ${SHARED}/app ${SHARED}/src)
target_include_directories(app SYSTEM PRIVATE ${ZLIB_DIR} ${STB_DIR} ${SDK}/include/stb)
target_compile_options(app PRIVATE -O2 -Wall -std=gnu11)
target_compile_definitions(app PRIVATE SOUNDSHAPER_PS4 SOUNDSHAPER_VERSION="${SOUNDSHAPER_VERSION}")

# For the root Makefile's preview, on a machine without the SDK
configure_file(${SDK}/include/stb/stb_truetype.h ${CMAKE_BINARY_DIR}/stb/stb_truetype.h COPYONLY)

set(ELF ${CMAKE_BINARY_DIR}/soundshaper.elf)
set(ROOT ${CMAKE_BINARY_DIR}/root)
add_custom_command(OUTPUT ${ROOT}/eboot.bin
  DEPENDS app
  COMMAND ${CMAKE_COMMAND} -E make_directory ${ROOT}
  COMMAND ld.lld -m elf_x86_64 -pie --script ${SDK}/link.x --eh-frame-hdr -L${SDK}/lib ${SDK}/lib/crt1.o
          --whole-archive $<TARGET_FILE:app> --no-whole-archive
          -lc -lkernel -lSceVideoOut -lScePad -lSceUserService -lSceSystemService -lSceSysmodule -lSceNet -lSceNetCtl -lSceSsl -lSceHttp
          -o ${ELF}
  COMMAND create-fself -in=${ELF} -out=${CMAKE_BINARY_DIR}/soundshaper.oelf --eboot ${ROOT}/eboot.bin --paid 0x3800000000000011
  VERBATIM)

# The package: what the system asks of every app comes with the SDK
set(SFO ${ROOT}/sce_sys/param.sfo)
set(FILES eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png sce_sys/pic0.png sce_sys/pic1.png sce_module/libc.prx
  sce_module/libSceFios2.prx font.ttf font-license.txt)
string(REPLACE ";" " " FILES_LIST "${FILES}")
set(PKG_TOOL ${CMAKE_COMMAND} -E env DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 PkgTool.Core)
set(SFO_COMMANDS)
foreach(entry
    "APP_TYPE|Integer|4|1" "APP_VER|Utf8|8|${SOUNDSHAPER_APP_VERSION}" "ATTRIBUTE|Integer|4|0" "CATEGORY|Utf8|4|gd"
    "CONTENT_ID|Utf8|48|${CONTENT_ID}" "DOWNLOAD_DATA_SIZE|Integer|4|0" "SYSTEM_VER|Integer|4|0" "TITLE|Utf8|128|SoundShaper"
    "TITLE_ID|Utf8|12|${TITLE_ID}" "VERSION|Utf8|8|${SOUNDSHAPER_APP_VERSION}")
  string(REPLACE "|" ";" e "${entry}")
  list(GET e 0 key)
  list(GET e 1 type)
  list(GET e 2 size)
  list(GET e 3 value)
  list(APPEND SFO_COMMANDS COMMAND ${PKG_TOOL} sfo_setentry ${SFO} ${key} --type ${type} --maxsize ${size} --value ${value})
endforeach()
set(PKG ${CMAKE_CURRENT_SOURCE_DIR}/pkg)
set(SAMPLE ${SDK}/samples/hello_world)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/soundshaper-ps4.pkg
  DEPENDS ${ROOT}/eboot.bin ${PKG}/icon0.png ${PKG}/font.ttf ${PKG}/font-license.txt
          ${SHARED}/art/start-screen.png ${CMAKE_CURRENT_SOURCE_DIR}/../VERSION
  COMMAND ${CMAKE_COMMAND} -E make_directory ${ROOT}/sce_sys/about ${ROOT}/sce_module
  COMMAND ${CMAKE_COMMAND} -E copy ${SAMPLE}/sce_sys/about/right.sprx ${ROOT}/sce_sys/about/right.sprx
  COMMAND ${CMAKE_COMMAND} -E copy ${SAMPLE}/sce_module/libc.prx ${SAMPLE}/sce_module/libSceFios2.prx ${ROOT}/sce_module
  COMMAND ${CMAKE_COMMAND} -E copy ${PKG}/icon0.png ${ROOT}/sce_sys/icon0.png
  # What is shown while the app opens (pic0), and behind it on the home screen (pic1)
  COMMAND ${CMAKE_COMMAND} -E copy ${SHARED}/art/start-screen.png ${ROOT}/sce_sys/pic0.png
  COMMAND ${CMAKE_COMMAND} -E copy ${SHARED}/art/start-screen.png ${ROOT}/sce_sys/pic1.png
  COMMAND ${CMAKE_COMMAND} -E copy ${PKG}/font.ttf ${PKG}/font-license.txt ${ROOT}
  COMMAND ${CMAKE_COMMAND} -E rm -f ${SFO}
  COMMAND ${PKG_TOOL} sfo_new ${SFO}
  ${SFO_COMMANDS}
  COMMAND ${CMAKE_COMMAND} -E chdir ${ROOT} create-gp4 -out soundshaper.gp4 --content-id=${CONTENT_ID} --files ${FILES_LIST}
  COMMAND ${CMAKE_COMMAND} -E chdir ${ROOT} ${PKG_TOOL} pkg_build soundshaper.gp4 ${CMAKE_BINARY_DIR}
  COMMAND ${CMAKE_COMMAND} -E rename ${CMAKE_BINARY_DIR}/${CONTENT_ID}.pkg ${CMAKE_BINARY_DIR}/soundshaper-ps4.pkg
  VERBATIM)
add_custom_target(package ALL DEPENDS ${CMAKE_BINARY_DIR}/soundshaper-ps4.pkg)
