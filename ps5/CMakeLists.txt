# SoundShaper for the PS5, as a PS5 app of its own: the shared app (../shared) on the PS5's part of it (src/), as the folder
# ShadowMountPlus puts on the home screen, and a .zip of it. Built in the vitals-ps5-sdk Docker image, as the root Makefile runs it: make ps5
#
# The SDK makes payloads; what turns the linked app into a PS5 app, and its libc.prx, is tooling/ (GPL-3.0, tooling/README.md)
cmake_minimum_required(VERSION 3.20)
# Both compilers are for the tools that run here; the app's own objects are told their target below
set(CMAKE_C_COMPILER /usr/bin/clang-18)
set(CMAKE_CXX_COMPILER /usr/bin/clang++-18)
set(CMAKE_BUILD_TYPE Release)
project(soundshaper-ps5 C CXX)
set(CMAKE_CXX_STANDARD 20)

include(${CMAKE_CURRENT_SOURCE_DIR}/../version.cmake)
set(TITLE_ID "PPSA77428")
set(CONCEPT_ID "77428")
string(REGEX REPLACE "^([0-9]+)\\.([0-9]+)$" "\\1.0\\2.000" CONTENT_VERSION "${SOUNDSHAPER_APP_VERSION}")

# zlib and stb_image, pinned and checked, the same as the PS3's
include(${CMAKE_CURRENT_SOURCE_DIR}/../ps3/dependencies.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/../shared/embed.cmake)

set(SDK /usr/local/ps5-payload-sdk)
set(SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../shared)
set(PS4 ${CMAKE_CURRENT_SOURCE_DIR}/../ps4)
set(TOOLING ${CMAKE_CURRENT_SOURCE_DIR}/tooling)
set(PKG ${CMAKE_CURRENT_SOURCE_DIR}/pkg)
set(ZLIB_SOURCES)
foreach(name adler32 crc32 deflate inffast inflate inftrees trees zutil compress uncompr)
  list(APPEND ZLIB_SOURCES ${ZLIB_DIR}/${name}.c)
endforeach()

# The screen SoundShaper adds to the game's own first ones, in the app itself
embed(${SHARED}/art/start-screen.png ${CMAKE_CURRENT_BINARY_DIR}/start_screen.h)
embed(${SHARED}/art/header-logo.png ${CMAKE_CURRENT_BINARY_DIR}/header_logo.h)

# ---- The tools ----
add_library(z_here STATIC ${ZLIB_SOURCES})
target_compile_options(z_here PRIVATE -O2 -w)
add_executable(app-tool ${TOOLING}/native_app_builder.cpp ${TOOLING}/self_container.cpp ${TOOLING}/elf_object.cpp
  ${TOOLING}/sce_module_writer.cpp)
target_include_directories(app-tool SYSTEM PRIVATE ${ZLIB_DIR})
target_link_libraries(app-tool PRIVATE z_here)
add_executable(libc-builder ${TOOLING}/libc_builder.cpp)
add_executable(dds tools/dds.c)
target_include_directories(dds SYSTEM PRIVATE ${STB_DIR})
target_link_libraries(dds PRIVATE m)

# ---- The app ----
add_library(app OBJECT
  ${ZLIB_SOURCES}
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
  # What draws on the PS4, which has nothing of that console in it
  ${PS4}/src/canvas_ps4.c
  ${PS4}/src/text_ps4.c
  # The PS5's part of it (platform.h, http.h)
  src/platform_ps5.c
  src/memory_ps5.c
  src/folders_ps5.c
  src/http_ps5.c
  ${TOOLING}/app_crt.cpp)
target_compile_options(app PRIVATE --target=x86_64-sie-ps5 -fvisibility-nodllstorageclass=default -isysroot ${SDK}
  $<$<COMPILE_LANGUAGE:CXX>:-isystem${SDK}/target/include/c++/v1> -isystem${SDK}/target/include -fno-stack-protector -fno-plt
  -femulated-tls -ffunction-sections -fdata-sections -O2 -Wall
  $<$<COMPILE_LANGUAGE:C>:-std=gnu11> $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions> $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)
target_include_directories(app PRIVATE ${CMAKE_CURRENT_BINARY_DIR} src ${PS4}/src ${SHARED}/app ${SHARED}/src)
target_include_directories(app SYSTEM PRIVATE ${ZLIB_DIR} ${STB_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
# The game and its mods are the PS4's. The app has one thread, and nothing here gives threads variables of their own
target_compile_definitions(app PRIVATE STBI_NO_THREAD_LOCALS SOUNDSHAPER_PS4 SOUNDSHAPER_PS5 SOUNDSHAPER_VERSION="${SOUNDSHAPER_VERSION}")

set(ROOT ${CMAKE_BINARY_DIR}/${TITLE_ID})
set(LINKED ${CMAKE_BINARY_DIR}/linked.elf)
set(ELF ${CMAKE_BINARY_DIR}/soundshaper.elf)
file(GLOB STUBS ${SDK}/target/lib/*.so)
add_custom_command(OUTPUT ${ROOT}/eboot.bin
  DEPENDS app $<TARGET_OBJECTS:app> app-tool ${TOOLING}/ps5-pie.ld ${TOOLING}/app-symbols.map ${TOOLING}/check_elf.py
  COMMAND ${CMAKE_COMMAND} -E make_directory ${ROOT}
  COMMAND ${SDK}/bin/prospero-lld -T ${TOOLING}/ps5-pie.ld --eh-frame-hdr --gc-sections --version-script ${TOOLING}/app-symbols.map
          -e _start -o ${LINKED} $<TARGET_OBJECTS:app> --as-needed ${STUBS}
  COMMAND app-tool link --in ${LINKED} --out ${ELF} --stub-dir ${SDK}/target/lib --module-sdk 0x02000009 --companion-sdk 0x08050001
          --file-name eboot.elf
  COMMAND ${CMAKE_COMMAND} -E rm -f ${CMAKE_BINARY_DIR}/imports.txt
  COMMAND python3 ${TOOLING}/check_elf.py ${LINKED} ${ELF} ${CMAKE_BINARY_DIR}/imports.txt
  COMMAND app-tool self --sign --in ${ELF} --out ${ROOT}/eboot.bin --magic 0x1D3D154F
  COMMAND_EXPAND_LISTS VERBATIM)

# The app's libc.prx, which the system asks of every app: made here, and the same bytes every time
add_custom_command(OUTPUT ${ROOT}/sce_module/libc.prx
  DEPENDS libc-builder app-tool ${TOOLING}/runtime/api-surface.txt ${TOOLING}/runtime/imports.txt
  COMMAND ${CMAKE_COMMAND} -E make_directory ${ROOT}/sce_module
  COMMAND libc-builder ${TOOLING}/runtime/api-surface.txt ${TOOLING}/runtime/imports.txt ${CMAKE_BINARY_DIR}/libc.elf
  COMMAND app-tool self --sign --in ${CMAKE_BINARY_DIR}/libc.elf --out ${ROOT}/sce_module/libc.prx
  COMMAND ${CMAKE_COMMAND} -E chdir ${ROOT}/sce_module sha256sum --check --strict ${TOOLING}/libc.prx.sha256
  VERBATIM)

# What is behind it on the home screen (pic0), and shown while it opens (pic1)
add_custom_command(OUTPUT ${ROOT}/sce_sys/pic0.dds ${ROOT}/sce_sys/pic1.dds
  DEPENDS dds ${PKG}/opener.png
  COMMAND ${CMAKE_COMMAND} -E make_directory ${ROOT}/sce_sys
  COMMAND dds ${PKG}/opener.png ${ROOT}/sce_sys/pic0.dds
  COMMAND ${CMAKE_COMMAND} -E copy ${ROOT}/sce_sys/pic0.dds ${ROOT}/sce_sys/pic1.dds
  VERBATIM)

configure_file(${PKG}/param.json.in ${CMAKE_BINARY_DIR}/param.json @ONLY)
set(ZIP ${CMAKE_BINARY_DIR}/soundshaper-ps5.zip)
add_custom_command(OUTPUT ${ZIP}
  DEPENDS ${ROOT}/eboot.bin ${ROOT}/sce_module/libc.prx ${ROOT}/sce_sys/pic0.dds ${CMAKE_BINARY_DIR}/param.json
          ${PS4}/pkg/icon0.png ${PS4}/pkg/font.ttf ${PS4}/pkg/font-license.txt ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE
  COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_BINARY_DIR}/param.json ${PS4}/pkg/icon0.png ${ROOT}/sce_sys
  COMMAND ${CMAKE_COMMAND} -E copy ${PS4}/pkg/font.ttf ${PS4}/pkg/font-license.txt ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE ${ROOT}
  COMMAND ${CMAKE_COMMAND} -E rm -f ${ZIP}
  COMMAND ${CMAKE_COMMAND} -E tar cf ${ZIP} --format=zip ${TITLE_ID}
  VERBATIM)
add_custom_target(package ALL DEPENDS ${ZIP})
