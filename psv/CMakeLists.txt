cmake_minimum_required(VERSION 3.5)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(SoundShaper C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "SoundShaper")
set(VITA_TITLEID "SSHP00001")
set(VITA_VERSION "01.41")

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -O2 -std=gnu99")

add_executable(soundshaper
  src/vita_main.c
  src/common.c
  src/md5.c
  src/psarc.c
  src/edits.c
  src/mods.c
  src/json.c
  src/text.c
  src/sha256.c
  src/zip.c
  src/server.c
  src/http.c
)

# The version, as mods.json says what made it: 01.20 as 1.20
string(REGEX REPLACE "^0+([0-9])" "\\1" SOUNDSHAPER_VERSION "${VITA_VERSION}")
target_compile_definitions(soundshaper PRIVATE SOUNDSHAPER_VERSION="${SOUNDSHAPER_VERSION}")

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
