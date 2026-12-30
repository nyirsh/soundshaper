# Pinned third-party sources, for the PS3's build and the PS4's, downloaded into the build folder on first use and checked against their SHA-256. To update one, change its
# version and SHA-256 together.

set(SOUNDSHAPER_DEPS_DIR "${CMAKE_BINARY_DIR}/deps")

# Downloads url into deps/name (skipped when the copy there already matches sha256) and stores its path in out_var. A failed or
# mismatching download stops the build.
function(soundshaper_download url name sha256 out_var)
  set(path "${SOUNDSHAPER_DEPS_DIR}/${name}")
  file(DOWNLOAD "${url}" "${path}" EXPECTED_HASH SHA256=${sha256} STATUS status)
  list(GET status 0 code)
  if(NOT code EQUAL 0)
    file(REMOVE "${path}")
    message(FATAL_ERROR "Download of ${url} failed: ${status}")
  endif()
  set(${out_var} "${path}" PARENT_SCOPE)
endfunction()

# zlib 1.3.1
soundshaper_download("https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz" "zlib-1.3.1.tar.gz"
  9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23 ZLIB_ARCHIVE)
set(ZLIB_DIR "${SOUNDSHAPER_DEPS_DIR}/zlib-1.3.1")
if(NOT EXISTS "${ZLIB_DIR}/zlib.h")
  file(ARCHIVE_EXTRACT INPUT "${ZLIB_ARCHIVE}" DESTINATION "${SOUNDSHAPER_DEPS_DIR}")
endif()

# stb_image 2.34, from the stb repository at that commit
set(STB_COMMIT 6b5799bae8a1fe3792691ef4b72ae26434c3e799)
set(STB_DIR "${SOUNDSHAPER_DEPS_DIR}/stb")
soundshaper_download("https://raw.githubusercontent.com/nothings/stb/${STB_COMMIT}/stb_image.h" "stb/stb_image.h"
  dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020 STB_HEADER)
