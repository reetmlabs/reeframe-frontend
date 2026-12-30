# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

# Sign-in tokens live in the system keychain through QtKeychain (BSD-3-Clause):
# the Secret Service through libsecret on Linux, the Keychain on macOS and the
# Credential Manager on Windows. An installed QtKeychain for Qt 6 is used when
# found; otherwise the pinned release is downloaded once into the build folder
# and built in as a static library. To build offline, pass that tarball with
# -DREEFRAME_QTKEYCHAIN_TARBALL=<path>.
#
# On Linux, libsecret's headers (libsecret-1-dev) are needed to reach the
# Secret Service; without them QtKeychain is built without it, and the app
# keeps tokens in its own database instead.
#
# Defines the target Reeframe::keychain.

set(REEFRAME_QTKEYCHAIN_TARBALL "" CACHE FILEPATH "QtKeychain source tarball")

find_package(Qt6Keychain CONFIG QUIET)
if(Qt6Keychain_FOUND)
    message(STATUS "Using installed QtKeychain ${Qt6Keychain_VERSION}")
    add_library(Reeframe::keychain ALIAS qt6keychain)
    return()
endif()

set(_qtk_url "https://github.com/frankosterfeld/qtkeychain/archive/refs/tags/0.15.0.tar.gz")
set(_qtk_sha256 "f4254dc8f0933b06d90672d683eab08ef770acd8336e44dfa030ce041dc2ca22")
if(REEFRAME_QTKEYCHAIN_TARBALL)
    set(_qtk_url "${REEFRAME_QTKEYCHAIN_TARBALL}")
endif()

if(UNIX AND NOT APPLE)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(_qtk_libsecret QUIET libsecret-1)
    endif()
    if(_qtk_libsecret_FOUND)
        set(LIBSECRET_SUPPORT ON CACHE BOOL "" FORCE)
    else()
        message(WARNING "libsecret-1 not found: tokens stay in the app database. "
                        "Install libsecret-1-dev to keep them in the system keychain.")
        set(LIBSECRET_SUPPORT OFF CACHE BOOL "" FORCE)
    endif()
endif()

include(FetchContent)
set(BUILD_WITH_QT6 ON CACHE BOOL "" FORCE)
set(BUILD_TEST_APPLICATION OFF CACHE BOOL "" FORCE)
set(BUILD_TRANSLATIONS OFF CACHE BOOL "" FORCE)
# Built in as a static library, without its own tests.
set(_qtk_shared ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS OFF)
# QtKeychain includes CTest itself; this project doesn't read BUILD_TESTING.
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(qtkeychain URL "${_qtk_url}" URL_HASH SHA256=${_qtk_sha256}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(qtkeychain)
set(BUILD_SHARED_LIBS ${_qtk_shared})
# A static QtKeychain keeps libsecret's link folder to itself.
if(_qtk_libsecret_FOUND AND _qtk_libsecret_LIBRARY_DIRS)
    foreach(_dir IN LISTS _qtk_libsecret_LIBRARY_DIRS)
        target_link_directories(qt6keychain INTERFACE $<BUILD_INTERFACE:${_dir}>)
    endforeach()
endif()

add_library(Reeframe::keychain ALIAS qt6keychain)
