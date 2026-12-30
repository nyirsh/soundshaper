cmake_minimum_required(VERSION 3.5...3.31)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(SoundShaper C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

# The version both consoles' apps have, ../VERSION ("1.41"): SOUNDSHAPER_VERSION, and the Vita's ##.## ("01.41")
include(${CMAKE_CURRENT_SOURCE_DIR}/../version.cmake)

set(VITA_APP_NAME "SoundShaper")
set(VITA_TITLEID "SSHP00001")
set(VITA_VERSION "${SOUNDSHAPER_APP_VERSION}")

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -O2 -std=gnu99")

set(SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../shared)

# The screen SoundShaper adds to the game's own first ones, in the app itself
include(${CMAKE_CURRENT_SOURCE_DIR}/../shared/embed.cmake)
embed(${CMAKE_CURRENT_SOURCE_DIR}/start-screen.png ${CMAKE_CURRENT_BINARY_DIR}/start_screen.h)
embed(${CMAKE_CURRENT_SOURCE_DIR}/../shared/art/header-logo.png ${CMAKE_CURRENT_BINARY_DIR}/header_logo.h)

add_executable(soundshaper
  # The app, the same on the PS3 (../shared)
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
  # The Vita's part of it (platform.h, text.h, http.h)
  src/platform_vita.c
  src/text_vita.c
  src/http_vita.c
)
target_include_directories(soundshaper PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${SHARED}/app ${SHARED}/src)
target_compile_definitions(soundshaper PRIVATE SOUNDSHAPER_VERSION="${SOUNDSHAPER_VERSION}")

# vita-elf-create puts the system's tables after the code, in what is left before the data's next 64 KB: when the code happened to end
# just before that, they did not fit ("Cannot allocate ... bytes for SCE data"). So the linker's own script, with room always left there
execute_process(COMMAND ${CMAKE_C_COMPILER} -Wl,--verbose OUTPUT_VARIABLE LINKER_SAYS ERROR_QUIET)
string(REGEX REPLACE ".*\n====+\n(.*)\n====+.*" "\\1" LINKER_SCRIPT "${LINKER_SAYS}")
string(REPLACE "  . = DATA_SEGMENT_ALIGN" "  . = . + 0x2000;\n  . = DATA_SEGMENT_ALIGN" ROOMY_SCRIPT "${LINKER_SCRIPT}")
if(ROOMY_SCRIPT STREQUAL LINKER_SCRIPT)
  message(WARNING "The linker's script is not as expected, so it is used as it is")
else()
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/soundshaper.ld "${ROOMY_SCRIPT}\n")
  target_link_options(soundshaper PRIVATE -Wl,-T,${CMAKE_CURRENT_BINARY_DIR}/soundshaper.ld)
endif()

target_link_libraries(soundshaper
  vita2d
  SceAppMgr_stub
  SceAppUtil_stub
  SceCommonDialog_stub
  SceCtrl_stub
  SceDisplay_stub
  SceGxm_stub
  SceHttp_stub
  SceNet_stub
  SceNetCtl_stub
  SceSsl_stub
  ScePgf_stub
  ScePvf_stub
  SceSysmodule_stub
  freetype
  png
  jpeg
  bz2
  z
  m
  c
)

# Unsafe: it reads another app's data
vita_create_self(eboot.bin soundshaper UNSAFE)
# The bubble and the LiveArea: 8-bit palette PNGs, the only kind the Vita takes there
vita_create_vpk(soundshaper.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  FILE sce_sys/icon0.png sce_sys/icon0.png
  FILE sce_sys/pic0.png sce_sys/pic0.png
  FILE sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
  FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
  FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
)
