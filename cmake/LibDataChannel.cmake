# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

# WebRTC live view uses libdatachannel (MPL-2.0) with the dependencies its
# release archive carries: libjuice (MPL-2.0), usrsctp (BSD-3-Clause),
# libSRTP (BSD-3-Clause) and plog (MIT). It is built in as a static library
# on OpenSSL, the TLS library the app already uses, so no other TLS or crypto
# library (GnuTLS, Nettle, Mbed TLS) comes in. The pinned release archive is
# downloaded once into the build folder; to build offline, pass it with
# -DREEFRAME_LIBDATACHANNEL_ARCHIVE=<path>.
#
# Needs OpenSSL's headers (libssl-dev). Defines Reeframe::datachannel.

set(REEFRAME_LIBDATACHANNEL_ARCHIVE "" CACHE FILEPATH "libdatachannel release archive")

set(_ldc_url "https://github.com/paullouisageneau/libdatachannel/releases/download/v0.25.0/libdatachannel-v0.25.0.zip")
set(_ldc_sha256 "237bef682765b9cdc455b705618e2bae9468bb68673ce5c4b1c510dad978beff")
if(REEFRAME_LIBDATACHANNEL_ARCHIVE)
    set(_ldc_url "${REEFRAME_LIBDATACHANNEL_ARCHIVE}")
endif()

include(FetchContent)
set(USE_GNUTLS OFF CACHE BOOL "" FORCE)
set(USE_MBEDTLS OFF CACHE BOOL "" FORCE)
set(USE_NICE OFF CACHE BOOL "" FORCE)
set(PREFER_SYSTEM_LIB OFF CACHE BOOL "" FORCE)
# Signaling goes over the site's own HTTPS connection (POST /live/sessions).
set(NO_WEBSOCKET ON CACHE BOOL "" FORCE)
set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
set(NO_TESTS ON CACHE BOOL "" FORCE)
# libSRTP: a newer compiler's warning must not stop the build.
set(ENABLE_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
set(LIBSRTP_TEST_APPS OFF CACHE BOOL "" FORCE)
set(_ldc_shared ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS OFF)
# EXCLUDE_FROM_ALL also keeps its install rules out of `cmake --install`.
# FetchContent takes it from CMake 3.28; older versions add the folder
# themselves.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
    FetchContent_Declare(libdatachannel URL "${_ldc_url}" URL_HASH SHA256=${_ldc_sha256}
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(libdatachannel)
else()
    FetchContent_Declare(libdatachannel URL "${_ldc_url}" URL_HASH SHA256=${_ldc_sha256}
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_GetProperties(libdatachannel)
    if(NOT libdatachannel_POPULATED)
        FetchContent_Populate(libdatachannel)
        add_subdirectory(${libdatachannel_SOURCE_DIR} ${libdatachannel_BINARY_DIR} EXCLUDE_FROM_ALL)
    endif()
endif()
set(BUILD_SHARED_LIBS ${_ldc_shared})

set_target_properties(datachannel-static PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(Reeframe::datachannel ALIAS datachannel-static)
