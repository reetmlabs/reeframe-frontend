# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

# Live tiles decode restreams with the FFmpeg libraries that Qt Multimedia
# ships next to the Qt libraries (LGPL, linked dynamically). Qt does not ship
# FFmpeg's headers, so they come from the FFmpeg release Qt builds from: the
# tarball pinned in packaging/deb/lgpl-sources.txt, downloaded once into the
# build folder. To build offline, pass that tarball with
# -DREEFRAME_FFMPEG_TARBALL=<path>, or headers of the same FFmpeg major
# version with -DREEFRAME_FFMPEG_INCLUDE_DIR=<dir>.
#
# Defines the target QtFFmpeg::libs.

set(REEFRAME_FFMPEG_INCLUDE_DIR "" CACHE PATH "FFmpeg headers matching Qt's FFmpeg libraries")
set(REEFRAME_FFMPEG_TARBALL "" CACHE FILEPATH "FFmpeg source tarball to take the headers from")

set(_ff_name "FFmpeg-n7.1")
set(_ff_url "https://github.com/FFmpeg/FFmpeg/archive/refs/tags/n7.1.tar.gz")
set(_ff_sha256 "7ddad2d992bd250a6c56053c26029f7e728bebf0f37f80cf3f8a0e6ec706431a")

if(REEFRAME_FFMPEG_INCLUDE_DIR)
    set(_ff_include "${REEFRAME_FFMPEG_INCLUDE_DIR}")
else()
    set(_ff_root "${CMAKE_BINARY_DIR}/_deps/ffmpeg-headers")
    set(_ff_include "${_ff_root}/${_ff_name}")
    if(NOT EXISTS "${_ff_include}/libavutil/avconfig.h")
        set(_ff_tarball "${REEFRAME_FFMPEG_TARBALL}")
        if(NOT _ff_tarball)
            set(_ff_tarball "${_ff_root}/${_ff_name}.tar.gz")
            if(NOT EXISTS "${_ff_tarball}")
                message(STATUS "Downloading FFmpeg headers: ${_ff_url}")
                file(DOWNLOAD "${_ff_url}" "${_ff_tarball}"
                    EXPECTED_HASH SHA256=${_ff_sha256} STATUS _ff_status)
                list(GET _ff_status 0 _ff_code)
                if(NOT _ff_code EQUAL 0)
                    file(REMOVE "${_ff_tarball}")
                    message(FATAL_ERROR "Could not download ${_ff_url}: ${_ff_status}. "
                        "Pass -DREEFRAME_FFMPEG_TARBALL or -DREEFRAME_FFMPEG_INCLUDE_DIR.")
                endif()
            endif()
        endif()
        file(SHA256 "${_ff_tarball}" _ff_actual)
        if(NOT _ff_actual STREQUAL _ff_sha256)
            message(FATAL_ERROR "${_ff_tarball} is not ${_ff_name} (SHA-256 ${_ff_actual})")
        endif()
        file(ARCHIVE_EXTRACT INPUT "${_ff_tarball}" DESTINATION "${_ff_root}"
            PATTERNS
                "${_ff_name}/libavutil/*.h"
                "${_ff_name}/libavcodec/*.h"
                "${_ff_name}/libavformat/*.h"
                "${_ff_name}/libswscale/*.h")
        # Written by FFmpeg's configure; these are its values on x86_64 and arm64.
        file(WRITE "${_ff_include}/libavutil/avconfig.h"
            "#ifndef AVUTIL_AVCONFIG_H\n#define AVUTIL_AVCONFIG_H\n"
            "#define AV_HAVE_BIGENDIAN 0\n#define AV_HAVE_FAST_UNALIGNED 1\n#endif\n")
    endif()
endif()

# Qt's FFmpeg libraries sit next to its own libraries.
get_target_property(_qt_core_lib Qt6::Core LOCATION)
get_filename_component(_qt_lib_dir "${_qt_core_lib}" DIRECTORY)

add_library(QtFFmpeg::libs INTERFACE IMPORTED)
target_include_directories(QtFFmpeg::libs SYSTEM INTERFACE "${_ff_include}")

foreach(_ff_lib avformat avcodec avutil swscale)
    string(TOUPPER "${_ff_lib}" _ff_upper)
    find_library(_ff_${_ff_lib}_path NAMES ${_ff_lib} PATHS "${_qt_lib_dir}" NO_DEFAULT_PATH)
    if(NOT _ff_${_ff_lib}_path)
        message(FATAL_ERROR "lib${_ff_lib} not found in ${_qt_lib_dir}. "
            "Install Qt Multimedia's FFmpeg libraries with Qt.")
    endif()
    # The headers must be of the same major version as the library.
    file(REAL_PATH "${_ff_${_ff_lib}_path}" _ff_real)
    string(REGEX MATCH "\\.so\\.([0-9]+)" _ff_so "${_ff_real}")
    set(_ff_lib_major "${CMAKE_MATCH_1}")
    file(GLOB _ff_version_headers "${_ff_include}/lib${_ff_lib}/version*.h")
    set(_ff_header_major "")
    foreach(_ff_header ${_ff_version_headers})
        file(STRINGS "${_ff_header}" _ff_define
            REGEX "#define LIB${_ff_upper}_VERSION_MAJOR +[0-9]+")
        if(_ff_define)
            string(REGEX MATCH "[0-9]+$" _ff_header_major "${_ff_define}")
        endif()
    endforeach()
    if(_ff_lib_major AND NOT _ff_lib_major STREQUAL _ff_header_major)
        message(FATAL_ERROR "lib${_ff_lib} in ${_qt_lib_dir} is version ${_ff_lib_major}, "
            "the headers in ${_ff_include} are for version ${_ff_header_major}")
    endif()
    target_link_libraries(QtFFmpeg::libs INTERFACE "${_ff_${_ff_lib}_path}")
endforeach()

# Qt's FFmpeg libraries load VA-API and OpenSSL through stub libraries in the
# same folder.
target_link_options(QtFFmpeg::libs INTERFACE "LINKER:-rpath-link,${_qt_lib_dir}")
