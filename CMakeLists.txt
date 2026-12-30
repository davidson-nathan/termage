cmake_minimum_required(VERSION 3.21)

# Out-of-source builds only: never write objects/binaries into the source
# tree. Configure with `cmake -B build` (see the Makefile wrapper).
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not allowed. Use: cmake -B build")
endif()

project(termage LANGUAGES C)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(TERMAGE_TARGET linux)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(TERMAGE_TARGET windows)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(TERMAGE_TARGET macos)
elseif(UNIX AND NOT CMAKE_SYSTEM_NAME MATCHES "^(Android|CYGWIN|MSYS|Emscripten|iOS|tvOS|watchOS|visionOS)$")
    set(TERMAGE_TARGET unix_generic)
else()
    message(FATAL_ERROR "Unsupported Termage target: ${CMAKE_SYSTEM_NAME}")
endif()

if(TERMAGE_TARGET STREQUAL "windows" OR TERMAGE_TARGET STREQUAL "unix_generic")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(TERMAGE_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/version.py"
                --root "${CMAKE_CURRENT_SOURCE_DIR}"
                --header "${TERMAGE_GENERATED_INCLUDE_DIR}/termage_version_generated.h"
        OUTPUT_VARIABLE TERMAGE_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE version_result)
    if(NOT version_result EQUAL 0)
        message(FATAL_ERROR "Unable to resolve Termage version")
    endif()
    string(REGEX MATCH "^([0-9]+)\\.([0-9]+)\\.([0-9]+)" numeric "${TERMAGE_VERSION}")
    set(TERMAGE_VERSION_MAJOR "${CMAKE_MATCH_1}")
    set(TERMAGE_VERSION_MINOR "${CMAKE_MATCH_2}")
    set(TERMAGE_VERSION_PATCH "${CMAKE_MATCH_3}")
    set(TERMAGE_VERSION_NUMERIC "${numeric}")
    set(PROJECT_VERSION "${numeric}")
    set(CMAKE_PROJECT_VERSION "${numeric}")
    set(termage_VERSION "${numeric}")
    set(termage_VERSION_MAJOR "${TERMAGE_VERSION_MAJOR}")
    set(termage_VERSION_MINOR "${TERMAGE_VERSION_MINOR}")
    set(termage_VERSION_PATCH "${TERMAGE_VERSION_PATCH}")
    set(TERMAGE_VERSION_HEADER "${TERMAGE_GENERATED_INCLUDE_DIR}/termage_version_generated.h")
else()
find_program(TERMAGE_GIT_EXECUTABLE git)
if(TERMAGE_GIT_EXECUTABLE)
    foreach(git_path IN ITEMS HEAD packed-refs refs refs/tags)
        execute_process(
            COMMAND "${TERMAGE_GIT_EXECUTABLE}" rev-parse --git-path "${git_path}"
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            OUTPUT_VARIABLE git_path_output
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE git_path_result
            ERROR_QUIET)
        if(git_path_result EQUAL 0)
            get_filename_component(git_path_absolute "${git_path_output}" ABSOLUTE
                                   BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
            if(EXISTS "${git_path_absolute}")
                set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                             "${git_path_absolute}")
            endif()
        endif()
    endforeach()
    execute_process(
        COMMAND "${TERMAGE_GIT_EXECUTABLE}" symbolic-ref --quiet HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE TERMAGE_GIT_BRANCH_REF
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE TERMAGE_GIT_BRANCH_RESULT
        ERROR_QUIET)
    if(TERMAGE_GIT_BRANCH_RESULT EQUAL 0)
        execute_process(
            COMMAND "${TERMAGE_GIT_EXECUTABLE}" rev-parse --git-path
                    "${TERMAGE_GIT_BRANCH_REF}"
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            OUTPUT_VARIABLE TERMAGE_GIT_BRANCH_PATH
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE TERMAGE_GIT_BRANCH_PATH_RESULT
            ERROR_QUIET)
        if(TERMAGE_GIT_BRANCH_PATH_RESULT EQUAL 0)
            get_filename_component(TERMAGE_GIT_BRANCH_PATH_ABSOLUTE
                                   "${TERMAGE_GIT_BRANCH_PATH}" ABSOLUTE
                                   BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
            if(EXISTS "${TERMAGE_GIT_BRANCH_PATH_ABSOLUTE}")
                set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                             "${TERMAGE_GIT_BRANCH_PATH_ABSOLUTE}")
            endif()
        endif()
    endif()
endif()

execute_process(
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/scripts/version.sh" full
    OUTPUT_VARIABLE TERMAGE_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE TERMAGE_VERSION_RESULT)
if(NOT TERMAGE_VERSION_RESULT EQUAL 0)
    message(FATAL_ERROR "Unable to derive the Termage version from Git")
endif()
execute_process(
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/scripts/version.sh" numeric
    OUTPUT_VARIABLE TERMAGE_VERSION_NUMERIC
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE TERMAGE_VERSION_NUMERIC_RESULT)
if(NOT TERMAGE_VERSION_NUMERIC_RESULT EQUAL 0)
    message(FATAL_ERROR "Unable to derive the numeric Termage package version")
endif()
foreach(component IN ITEMS major minor patch)
    string(TOUPPER "${component}" component_upper)
    execute_process(
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/scripts/version.sh" "${component}"
        OUTPUT_VARIABLE component_value
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE TERMAGE_VERSION_COMPONENT_RESULT)
    if(NOT TERMAGE_VERSION_COMPONENT_RESULT EQUAL 0)
        message(FATAL_ERROR "Unable to derive Termage version component ${component}")
    endif()
    set(TERMAGE_VERSION_${component_upper} "${component_value}")
endforeach()
set(PROJECT_VERSION "${TERMAGE_VERSION_NUMERIC}")
set(CMAKE_PROJECT_VERSION "${TERMAGE_VERSION_NUMERIC}")
set(termage_VERSION "${TERMAGE_VERSION_NUMERIC}")
set(termage_VERSION_MAJOR "${TERMAGE_VERSION_MAJOR}")
set(termage_VERSION_MINOR "${TERMAGE_VERSION_MINOR}")
set(termage_VERSION_PATCH "${TERMAGE_VERSION_PATCH}")
execute_process(
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/scripts/version.sh" generate
            c-header "${CMAKE_CURRENT_SOURCE_DIR}/include/termage_version_generated.h"
            "${TERMAGE_VERSION}"
    RESULT_VARIABLE TERMAGE_VERSION_HEADER_RESULT)
if(NOT TERMAGE_VERSION_HEADER_RESULT EQUAL 0)
    message(FATAL_ERROR "Unable to generate the Termage public version header")
endif()

    set(TERMAGE_VERSION_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/include/termage_version_generated.h")
endif()

if(TERMAGE_TARGET STREQUAL "unix_generic" OR (TERMAGE_TARGET STREQUAL "windows" AND MSVC))
    # Generic Unix and the MSVC frontend use the C17-compatible sources.
    set(TERMAGE_C_STANDARD 17)
else()
    set(TERMAGE_C_STANDARD 23)
endif()
set(CMAKE_C_STANDARD ${TERMAGE_C_STANDARD})
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# The shared-library ABI series is independent from the Git-derived release version.
set(TERMAGE_SOVERSION 3)

option(TERMAGE_BUILD_TESTS "Build unit tests" ON)
option(TERMAGE_BUILD_CLI "Build and install the Termage command-line tool" ${PROJECT_IS_TOP_LEVEL})
option(TERMAGE_FUZZING "Build fuzz targets" OFF)
option(TERMAGE_BUILD_CONFORMANCE "Build pseudo-terminal conformance tests" OFF)
option(TERMAGE_WARNINGS_AS_ERRORS "Treat warnings as errors" ON)
option(TERMAGE_SVG
       "Enable runtime SVG decoding through librsvg/cairo/gobject" OFF)
if(TERMAGE_TARGET STREQUAL "windows" AND TERMAGE_SVG)
    message(FATAL_ERROR "TERMAGE_SVG is not supported on Windows")
endif()
if(TERMAGE_TARGET STREQUAL "windows" AND (TERMAGE_BUILD_CONFORMANCE OR TERMAGE_FUZZING))
    message(FATAL_ERROR "POSIX conformance and fuzz targets are unavailable on Windows")
endif()

# Codec selection is deliberately a configure-time decision. The default
# remains a completely self-contained build; the system variants are for
# distributors and applications which already carry hardened codec packages.
set(TERMAGE_JPEG "vendor" CACHE STRING
    "JPEG implementation: vendor or system")
set_property(CACHE TERMAGE_JPEG PROPERTY STRINGS vendor system)
set(TERMAGE_WEBP "vendor" CACHE STRING
    "WebP implementation: vendor or system")
set_property(CACHE TERMAGE_WEBP PROPERTY STRINGS vendor system)

string(TOLOWER "${TERMAGE_JPEG}" TERMAGE_JPEG_BACKEND)
string(TOLOWER "${TERMAGE_WEBP}" TERMAGE_WEBP_BACKEND)

if(NOT TERMAGE_JPEG_BACKEND STREQUAL "vendor" AND
   NOT TERMAGE_JPEG_BACKEND STREQUAL "system")
    message(FATAL_ERROR
        "TERMAGE_JPEG must be 'vendor' or 'system' (got '${TERMAGE_JPEG}')")
endif()

if(NOT TERMAGE_WEBP_BACKEND STREQUAL "vendor" AND
   NOT TERMAGE_WEBP_BACKEND STREQUAL "system")
    message(FATAL_ERROR
        "TERMAGE_WEBP must be 'vendor' or 'system' (got '${TERMAGE_WEBP}')")
endif()

set(TERMAGE_SYSTEM_CODEC_INCLUDE_DIRS)
set(TERMAGE_SYSTEM_CODEC_LIBRARIES)
set(TERMAGE_CODEC_DEFINITIONS)
set(TERMAGE_PKGCONFIG_REQUIRES_PRIVATE)
set(TERMAGE_PKGCONFIG_LIBS_PRIVATE)
if(NOT TERMAGE_TARGET STREQUAL "windows")
    set(TERMAGE_PKGCONFIG_LIBS_PRIVATE "-lm")
endif()
set(TERMAGE_SVG_THREAD_LIBRARIES)
set(TERMAGE_MATH_LIBRARY)
if(NOT TERMAGE_TARGET STREQUAL "windows")
    set(TERMAGE_MATH_LIBRARY m)
endif()
if(TERMAGE_TARGET STREQUAL "unix_generic")
    include(CheckCSourceCompiles)
    include(CMakePushCheckState)
    cmake_push_check_state(RESET)
    set(math_test "#include <math.h>\nint main(void) { volatile double x = 2; return pow(x, x) < 0; }")
    check_c_source_compiles("${math_test}" TERMAGE_MATH_IN_LIBC)
    if(TERMAGE_MATH_IN_LIBC)
        set(TERMAGE_MATH_LIBRARY "")
        set(TERMAGE_PKGCONFIG_LIBS_PRIVATE "")
    else()
        set(CMAKE_REQUIRED_LIBRARIES m)
        check_c_source_compiles("${math_test}" TERMAGE_MATH_IN_LIBM)
        if(NOT TERMAGE_MATH_IN_LIBM)
            message(FATAL_ERROR "Generic Unix requires linkable C math functions")
        endif()
    endif()
    cmake_pop_check_state()
endif()

if(TERMAGE_JPEG_BACKEND STREQUAL "system")
    find_package(JPEG QUIET)

    if(NOT JPEG_FOUND)
        message(FATAL_ERROR
            "TERMAGE_JPEG=system requested, but libjpeg was not found. "
            "Install libjpeg-turbo/libjpeg development headers and library, "
            "or use -DTERMAGE_JPEG=vendor.")
    endif()

    # Keep the include path explicit for older FindJPEG modules. Newer CMake
    # versions expose it through JPEG::JPEG, while older ones only populate
    # JPEG_INCLUDE_DIR(S).
    if(JPEG_INCLUDE_DIRS)
        list(APPEND TERMAGE_SYSTEM_CODEC_INCLUDE_DIRS ${JPEG_INCLUDE_DIRS})
    elseif(JPEG_INCLUDE_DIR)
        list(APPEND TERMAGE_SYSTEM_CODEC_INCLUDE_DIRS ${JPEG_INCLUDE_DIR})
    endif()

    if(TARGET JPEG::JPEG)
        list(APPEND TERMAGE_SYSTEM_CODEC_LIBRARIES JPEG::JPEG)
    elseif(JPEG_LIBRARIES)
        list(APPEND TERMAGE_SYSTEM_CODEC_LIBRARIES ${JPEG_LIBRARIES})
    else()
        message(FATAL_ERROR
            "TERMAGE_JPEG=system found libjpeg headers but no linkable "
            "library. Install the libjpeg development package or use "
            "-DTERMAGE_JPEG=vendor.")
    endif()

    list(APPEND TERMAGE_CODEC_DEFINITIONS TERMAGE_CODEC_JPEG_SYSTEM=1)
    list(APPEND TERMAGE_PKGCONFIG_REQUIRES_PRIVATE "libjpeg")
endif()

if(TERMAGE_WEBP_BACKEND STREQUAL "system")
    # libwebp's demux API is a separate link component on many Unix systems;
    # require both pkg-config modules instead of assuming -lwebpdemux is
    # present whenever the decoder is installed.
    find_package(PkgConfig QUIET)

    if(NOT PkgConfig_FOUND OR NOT PKG_CONFIG_EXECUTABLE)
        message(FATAL_ERROR
            "TERMAGE_WEBP=system requested, but pkg-config is unavailable. "
            "Install pkg-config plus libwebp/libwebpdemux development files, "
            "or use -DTERMAGE_WEBP=vendor.")
    endif()

    pkg_check_modules(TERMAGE_WEBP_SYSTEM QUIET IMPORTED_TARGET
                      libwebp>=1.2 libwebpdemux>=1.2)

    if(NOT TERMAGE_WEBP_SYSTEM_FOUND)
        message(FATAL_ERROR
            "TERMAGE_WEBP=system requested, but pkg-config could not find "
            "libwebp >= 1.2 and libwebpdemux >= 1.2. Install both development "
            "packages or use -DTERMAGE_WEBP=vendor.")
    endif()

    # IMPORTED_TARGET carries these paths transitively for normal targets, but
    # retaining the pkg-config result here also covers older CMake generators
    # and makes the system header search path visible to every internal shim.
    if(TERMAGE_WEBP_SYSTEM_INCLUDE_DIRS)
        list(APPEND TERMAGE_SYSTEM_CODEC_INCLUDE_DIRS
             ${TERMAGE_WEBP_SYSTEM_INCLUDE_DIRS})
    endif()

    list(APPEND TERMAGE_SYSTEM_CODEC_LIBRARIES PkgConfig::TERMAGE_WEBP_SYSTEM)
    list(APPEND TERMAGE_CODEC_DEFINITIONS TERMAGE_CODEC_WEBP_SYSTEM=1)
    list(APPEND TERMAGE_PKGCONFIG_REQUIRES_PRIVATE
         "libwebp >= 1.2" "libwebpdemux >= 1.2")
endif()

message(STATUS "termage JPEG backend: ${TERMAGE_JPEG_BACKEND}")
message(STATUS "termage WebP backend: ${TERMAGE_WEBP_BACKEND}")
message(STATUS "termage SVG runtime: ${TERMAGE_SVG}")

if(TERMAGE_SVG)
    list(APPEND TERMAGE_CODEC_DEFINITIONS TERMAGE_CODEC_SVG=1)

    find_package(Threads REQUIRED)
    if(TERMAGE_TARGET STREQUAL "unix_generic")
        include(CheckSymbolExists)
        include(CMakePushCheckState)
        cmake_push_check_state(RESET)
        set(CMAKE_REQUIRED_LIBRARIES ${CMAKE_DL_LIBS})
        check_symbol_exists(dlopen "dlfcn.h" TERMAGE_HAS_DLOPEN)
        cmake_pop_check_state()
        if(NOT TERMAGE_HAS_DLOPEN)
            message(FATAL_ERROR "TERMAGE_SVG requires dlopen and dlfcn.h on Generic Unix")
        endif()
    endif()
    list(APPEND TERMAGE_SVG_THREAD_LIBRARIES Threads::Threads)
    if(CMAKE_THREAD_LIBS_INIT)
        list(APPEND TERMAGE_PKGCONFIG_LIBS_PRIVATE
             "${CMAKE_THREAD_LIBS_INIT}")
    endif()

    # Only the platform dynamic-loader shim is linked. librsvg, cairo, and
    # gobject are discovered by src/codec/svg.c at runtime, never at link
    # time, so TERMAGE_SVG does not add their development packages here.
    if(CMAKE_DL_LIBS)
        foreach(termage_dl_lib IN LISTS CMAKE_DL_LIBS)
            if(termage_dl_lib MATCHES "^-l")
                list(APPEND TERMAGE_PKGCONFIG_LIBS_PRIVATE
                     "${termage_dl_lib}")
            else()
                list(APPEND TERMAGE_PKGCONFIG_LIBS_PRIVATE
                     "-l${termage_dl_lib}")
            endif()
        endforeach()
    endif()
endif()

string(JOIN " " TERMAGE_PKGCONFIG_LIBS_PRIVATE_TEXT
       ${TERMAGE_PKGCONFIG_LIBS_PRIVATE})
if(TERMAGE_PKGCONFIG_REQUIRES_PRIVATE)
    string(JOIN " " TERMAGE_PKGCONFIG_REQUIRES_PRIVATE_TEXT
           ${TERMAGE_PKGCONFIG_REQUIRES_PRIVATE})
else()
    set(TERMAGE_PKGCONFIG_REQUIRES_PRIVATE_TEXT "")
endif()

# Shared with the Rust build and amalgamator. Each source has one provider.
set(TERMAGE_SOURCE_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/sources.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${TERMAGE_SOURCE_MANIFEST}")
file(STRINGS "${TERMAGE_SOURCE_MANIFEST}" TERMAGE_SOURCE_ENTRIES)
set(TERMAGE_SOURCES)
foreach(entry IN LISTS TERMAGE_SOURCE_ENTRIES)
    if(entry MATCHES "^#" OR entry STREQUAL "")
        continue()
    endif()
    if(NOT entry MATCHES "^(common|posix|linux|macos|windows|unix_generic) (src/.+\\.c)$")
        message(FATAL_ERROR "Invalid Termage source entry: ${entry}")
    endif()
    set(provider "${CMAKE_MATCH_1}")
    set(source "${CMAKE_MATCH_2}")
    if(provider STREQUAL "common" OR provider STREQUAL TERMAGE_TARGET OR
       (provider STREQUAL "posix" AND NOT TERMAGE_TARGET STREQUAL "windows"))
        list(APPEND TERMAGE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/${source}")
    endif()
endforeach()

if(NOT TERMAGE_TARGET STREQUAL "windows")
include(CheckSymbolExists)
include(CMakePushCheckState)
cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_DEFINITIONS -D_POSIX_C_SOURCE=200809L)
if(TERMAGE_TARGET STREQUAL "unix_generic")
    include(CheckCSourceCompiles)
    include(CheckLibraryExists)
    list(APPEND CMAKE_REQUIRED_DEFINITIONS -D_XOPEN_SOURCE=700)
    check_c_source_compiles("
        #include <unistd.h>
        #include <fcntl.h>
        #include <termios.h>
        #include <poll.h>
        #include <stdlib.h>
        #include <sys/stat.h>
        #if !defined(_POSIX_VERSION) || _POSIX_VERSION < 200809L
        #error POSIX.1-2008 required
        #endif
        int main(void) {
            struct termios t; struct stat s; struct pollfd p;
            char *r = realpath(\".\", 0);
            (void)r; (void)tcgetattr(0, &t); (void)tcsetattr(0, TCSANOW, &t);
            (void)poll(&p, 0, 0); (void)fcntl(0, F_GETFL);
            (void)fstat(0, &s); (void)isatty(0); return 0;
        }" TERMAGE_HAS_REQUIRED_POSIX)
    if(NOT TERMAGE_HAS_REQUIRED_POSIX)
        message(FATAL_ERROR "Generic Unix requires POSIX.1-2008 realpath, termios, poll, fcntl and file descriptor APIs")
    endif()
    check_c_source_compiles("
        #include <sys/ioctl.h>
        int main(void) { struct winsize w; w.ws_col = 0; w.ws_row = 0; return ioctl(0, TIOCGWINSZ, &w); }
        " TERMAGE_UNIX_WINSIZE)
    if(TERMAGE_UNIX_WINSIZE)
        check_c_source_compiles("
            #include <sys/ioctl.h>
            int main(void) { struct winsize w = {0}; return w.ws_xpixel + w.ws_ypixel; }
            " TERMAGE_UNIX_WINSIZE_PIXELS)
    endif()
    check_symbol_exists(ttyname_r "unistd.h" TERMAGE_UNIX_CURSOR_QUERY)
    set(TERMAGE_HAS_PTY TRUE)
    foreach(symbol IN ITEMS posix_openpt grantpt unlockpt ptsname)
        check_symbol_exists(${symbol} "stdlib.h;fcntl.h" TERMAGE_HAS_${symbol})
        if(NOT TERMAGE_HAS_${symbol})
            set(TERMAGE_HAS_PTY FALSE)
        endif()
    endforeach()
    check_c_source_compiles("
        #include <sys/stat.h>
        int main(void) { struct stat s = {0}; return s.st_mtim.tv_nsec + s.st_ctim.tv_nsec; }
        " TERMAGE_UNIX_STAT_TIM)
    foreach(feature IN ITEMS WINSIZE WINSIZE_PIXELS CURSOR_QUERY STAT_TIM)
        if(TERMAGE_UNIX_${feature})
            set(value 1)
        else()
            set(value 0)
        endif()
        add_compile_definitions(TERMAGE_UNIX_${feature}=${value})
    endforeach()
    add_compile_definitions(_POSIX_C_SOURCE=200809L _XOPEN_SOURCE=700)
    check_symbol_exists(CLOCK_MONOTONIC "time.h" TERMAGE_HAS_CLOCK_MONOTONIC)
    if(NOT TERMAGE_HAS_CLOCK_MONOTONIC)
        message(FATAL_ERROR "Generic Unix requires CLOCK_MONOTONIC")
    endif()
endif()
check_symbol_exists(clock_gettime "time.h" TERMAGE_HAS_POSIX_CLOCK_GETTIME)
if(NOT TERMAGE_HAS_POSIX_CLOCK_GETTIME)
    if(TERMAGE_TARGET STREQUAL "unix_generic")
        check_library_exists(rt clock_gettime "" TERMAGE_CLOCK_IN_RT)
        if(TERMAGE_CLOCK_IN_RT)
            set(TERMAGE_CLOCK_LIBRARY rt)
            string(APPEND TERMAGE_PKGCONFIG_LIBS_PRIVATE_TEXT " -lrt")
            set(CMAKE_REQUIRED_LIBRARIES rt)
            unset(TERMAGE_HAS_POSIX_CLOCK_GETTIME CACHE)
            check_symbol_exists(clock_gettime "time.h" TERMAGE_HAS_POSIX_CLOCK_GETTIME)
        endif()
    endif()
    if(NOT TERMAGE_HAS_POSIX_CLOCK_GETTIME)
        message(FATAL_ERROR "Termage requires clock_gettime with CLOCK_MONOTONIC for monotonic deadlines")
    endif()
endif()
check_symbol_exists(CLOCK_THREAD_CPUTIME_ID "time.h" TERMAGE_HAS_THREAD_CPU_CLOCK)
cmake_pop_check_state()
endif()

# Vendor sources compile without -Werror / strict warnings. Listed
# explicitly for determinism.
# libwebp decode/demux subset;
# SIMD stays disabled: the vendored config.h undefines WEBP_HAVE_SSE2 etc.,
# and the webp sources are compiled with -DHAVE_CONFIG_H so cpu.h honors it.
set(TERMAGE_WEBP_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dec/alpha_dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dec/buffer_dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dec/frame_dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dec/idec_dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dec/io_dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dec/quant_dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dec/tree_dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dec/vp8_dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dec/vp8l_dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dec/webp_dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dsp/alpha_processing.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dsp/cpu.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dsp/dec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dsp/dec_clip_tables.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dsp/filters.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dsp/lossless.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dsp/rescaler.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dsp/upsampling.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/dsp/yuv.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/utils/bit_reader_utils.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/utils/color_cache_utils.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/utils/filters_utils.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/utils/huffman_utils.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/utils/palette.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/utils/quant_levels_dec_utils.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/utils/random_utils.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/utils/rescaler_utils.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/utils/thread_utils.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/utils/utils.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/demux/anim_decode.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp/src/demux/demux.c")

set(TERMAGE_VENDOR_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/miniz/miniz.c")

if(TERMAGE_JPEG_BACKEND STREQUAL "vendor")
    list(APPEND TERMAGE_VENDOR_SOURCES
         "${CMAKE_CURRENT_SOURCE_DIR}/vendor/jpeg/stb_image_impl.c")
endif()

if(TERMAGE_WEBP_BACKEND STREQUAL "vendor")
    list(APPEND TERMAGE_VENDOR_SOURCES ${TERMAGE_WEBP_SOURCES})
endif()

set(TERMAGE_PUBLIC_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")
set(TERMAGE_PRIVATE_INCLUDE_DIRS
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/backends"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/codec"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/detect"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/passthrough"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/miniz"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/jpeg"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webp")

include(CheckCCompilerFlag)
function(termage_supported_flags output)
    set(flags)
    foreach(flag IN LISTS ARGN)
        # GCC silently accepts unknown -Wno-* flags. Probe the positive form.
        string(REPLACE "-Wno-" "-W" probe "${flag}")
        string(MAKE_C_IDENTIFIER "TERMAGE_HAS_${probe}" result)
        check_c_compiler_flag("${probe}" ${result})
        if(${result})
            list(APPEND flags "${flag}")
        endif()
    endforeach()
    set(${output} "${flags}" PARENT_SCOPE)
endfunction()

if(MSVC)
    # clang-cl interprets -Wall as every diagnostic, including padding and
    # unsafe-buffer diagnostics. Use the MSVC warning levels for this driver.
    set(TERMAGE_BASE_WARNINGS /W3)
    set(TERMAGE_STRICT_WARNINGS /WX)
    set(TERMAGE_VENDOR_FLAGS /W0)
    set(TERMAGE_WEBP_FLAGS /W0)
    set(TERMAGE_JPEG_FLAGS /W0)
else()
    termage_supported_flags(TERMAGE_BASE_WARNINGS -Wall -Wextra -Wpedantic)
    termage_supported_flags(TERMAGE_STRICT_WARNINGS -Werror -Wconversion -Wshadow)
    termage_supported_flags(TERMAGE_VENDOR_FLAGS -Wno-error -Wno-conversion -Wno-shadow)
    termage_supported_flags(TERMAGE_WEBP_FLAGS -Wno-pedantic)
    termage_supported_flags(TERMAGE_JPEG_FLAGS -Wno-unused-parameter)
endif()

function(termage_apply_warnings target_name)
    target_compile_options(${target_name} PRIVATE ${TERMAGE_BASE_WARNINGS})
    if(TERMAGE_WARNINGS_AS_ERRORS)
        target_compile_options(${target_name} PRIVATE ${TERMAGE_STRICT_WARNINGS})
    endif()
endfunction()

include(GNUInstallDirs)
function(termage_configure_lib target_name)
    target_include_directories(${target_name}
        PUBLIC
            $<BUILD_INTERFACE:${TERMAGE_GENERATED_INCLUDE_DIR}>
            $<BUILD_INTERFACE:${TERMAGE_PUBLIC_INCLUDE_DIR}>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        PRIVATE
            ${TERMAGE_PRIVATE_INCLUDE_DIRS}
            ${TERMAGE_SYSTEM_CODEC_INCLUDE_DIRS})
    if(TERMAGE_CODEC_DEFINITIONS)
        target_compile_definitions(${target_name} PRIVATE
            ${TERMAGE_CODEC_DEFINITIONS})
    endif()
    if(TERMAGE_SYSTEM_CODEC_LIBRARIES)
        target_link_libraries(${target_name} PRIVATE
            ${TERMAGE_SYSTEM_CODEC_LIBRARIES})
    endif()
    if(TERMAGE_SVG AND CMAKE_DL_LIBS)
        target_link_libraries(${target_name} PRIVATE ${CMAKE_DL_LIBS})
    endif()
    if(TERMAGE_SVG_THREAD_LIBRARIES)
        target_link_libraries(${target_name} PRIVATE
            ${TERMAGE_SVG_THREAD_LIBRARIES})
    endif()
    # The vendored stb_image and several in-tree paths use libm. Link it into
    # the library targets themselves so shared consumers do not need to add a
    # dependency that is intentionally private in termage.pc.
    if(NOT TERMAGE_TARGET STREQUAL "windows")
        if(TERMAGE_MATH_LIBRARY)
            target_link_libraries(${target_name} PRIVATE ${TERMAGE_MATH_LIBRARY})
        endif()
        if(TERMAGE_CLOCK_LIBRARY)
            target_link_libraries(${target_name} PRIVATE ${TERMAGE_CLOCK_LIBRARY})
        endif()
        if(TERMAGE_TARGET STREQUAL "unix_generic")
            target_compile_definitions(${target_name} PRIVATE TERMAGE_VERSION_FROM_GENERATED)
        endif()
    else()
        target_compile_definitions(${target_name} PRIVATE TERMAGE_VERSION_FROM_GENERATED)
    endif()
    if(TERMAGE_HAS_THREAD_CPU_CLOCK)
        target_compile_definitions(${target_name} PRIVATE TERMAGE_HAS_THREAD_CPU_CLOCK=1)
    else()
        target_compile_definitions(${target_name} PRIVATE TERMAGE_HAS_THREAD_CPU_CLOCK=0)
    endif()
    # Termage reads files itself and only uses miniz on memory buffers.
    target_compile_definitions(${target_name} PRIVATE MINIZ_NO_STDIO)
    termage_apply_warnings(${target_name})
    set_target_properties(${target_name} PROPERTIES
        OUTPUT_NAME termage
        C_STANDARD ${TERMAGE_C_STANDARD}
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF)
endfunction()

add_library(termage_static STATIC ${TERMAGE_SOURCES} ${TERMAGE_VENDOR_SOURCES})
termage_configure_lib(termage_static)

add_library(termage_bench_static STATIC ${TERMAGE_SOURCES} ${TERMAGE_VENDOR_SOURCES})
termage_configure_lib(termage_bench_static)
target_sources(termage_bench_static PRIVATE benchmarks/bench_timing.c)
set_target_properties(termage_bench_static PROPERTIES OUTPUT_NAME termage_bench)
target_compile_definitions(termage_bench_static PRIVATE TERMAGE_BENCH_INSTRUMENT=1)

add_library(termage_shared SHARED ${TERMAGE_SOURCES} ${TERMAGE_VENDOR_SOURCES})
termage_configure_lib(termage_shared)
if(TERMAGE_TARGET STREQUAL "windows")
    set_target_properties(termage_static PROPERTIES OUTPUT_NAME termage_static)
    target_compile_definitions(termage_shared PRIVATE TERMAGE_BUILD_DLL INTERFACE TERMAGE_USE_DLL)
endif()
set_target_properties(termage_shared PROPERTIES
    VERSION ${TERMAGE_VERSION_MAJOR}.${TERMAGE_VERSION_MINOR}.${TERMAGE_VERSION_PATCH}
    SOVERSION ${TERMAGE_SOVERSION})

# Keep implementation and vendored codec symbols private in the shared ABI.
# The static library intentionally remains unversion-scripted so amalgamation
# and static consumers retain their normal link semantics.
if(UNIX AND NOT APPLE)
    include(CheckLinkerFlag)
    set(termage_map "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/cmake/termage.map")
    check_linker_flag(C "${termage_map}" TERMAGE_HAS_VERSION_SCRIPT)
    if(TERMAGE_HAS_VERSION_SCRIPT)
        target_link_options(termage_shared PRIVATE "${termage_map}")
    else()
        # Only use the public header's GCC visibility pragmas on compilers
        # known to implement them. Never silently export the private codecs.
        check_c_compiler_flag("-fvisibility=hidden" TERMAGE_HAS_HIDDEN_VISIBILITY)
        if(NOT TERMAGE_HAS_HIDDEN_VISIBILITY OR
           NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|IntelLLVM)$")
            message(FATAL_ERROR "Shared library requires a version script or symbol visibility support")
        endif()
        target_compile_options(termage_shared PRIVATE -fvisibility=hidden)
        target_compile_definitions(termage_shared PRIVATE TERMAGE_EXPORT_PUBLIC)
    endif()
elseif(APPLE)
    target_link_options(termage_shared PRIVATE
        "LINKER:-exported_symbols_list,${CMAKE_CURRENT_SOURCE_DIR}/cmake/termage.exports")
endif()

if(TERMAGE_VENDOR_SOURCES)
    set_source_files_properties(${TERMAGE_VENDOR_SOURCES}
        PROPERTIES COMPILE_OPTIONS "${TERMAGE_VENDOR_FLAGS}")
endif()

# Compile libwebp with HAVE_CONFIG_H so cpu.h picks up the vendored
# config.h, which undefines WEBP_HAVE_SSE2/SSE41/NEON and WEBP_USE_THREAD.
# This keeps SIMD (and threading) disabled; do NOT apply to miniz/stb_image.
if(TERMAGE_WEBP_BACKEND STREQUAL "vendor")
    set_source_files_properties(${TERMAGE_WEBP_SOURCES}
        PROPERTIES COMPILE_DEFINITIONS "HAVE_CONFIG_H")
    # Vendored libwebp uses an object-pointer sentinel for its CPU-info
    # callback, which GCC diagnoses under -Wpedantic.
    set_property(SOURCE ${TERMAGE_WEBP_SOURCES} APPEND PROPERTY COMPILE_OPTIONS
        "${TERMAGE_WEBP_FLAGS}")
endif()

if(TERMAGE_JPEG_BACKEND STREQUAL "vendor")
    # stb_image leaves this parameter unused when the enabled format checks
    # are compiled out.
    set_property(SOURCE
        "${CMAKE_CURRENT_SOURCE_DIR}/vendor/jpeg/stb_image_impl.c"
        APPEND PROPERTY COMPILE_OPTIONS "${TERMAGE_JPEG_FLAGS}")
endif()

include(GNUInstallDirs)

set_target_properties(termage_static PROPERTIES EXPORT_NAME static)
set_target_properties(termage_shared PROPERTIES EXPORT_NAME shared)
add_library(termage_default INTERFACE)
set_target_properties(termage_default PROPERTIES EXPORT_NAME termage)
target_link_libraries(termage_default INTERFACE termage_shared)
add_library(termage_cpp INTERFACE)
set_target_properties(termage_cpp PROPERTIES EXPORT_NAME cpp)
target_link_libraries(termage_cpp INTERFACE termage_default)
target_compile_features(termage_cpp INTERFACE cxx_std_20)
target_include_directories(termage_cpp INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/bindings/cpp/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
add_library(termage::static ALIAS termage_static)
add_library(termage::shared ALIAS termage_shared)
add_library(termage::termage ALIAS termage_default)
add_library(termage::cpp ALIAS termage_cpp)

if(TERMAGE_BUILD_CLI)
    add_executable(termage_cli cli/main.c cli/options.c cli/commands.c)
    set_target_properties(termage_cli PROPERTIES OUTPUT_NAME termage)
    target_link_libraries(termage_cli PRIVATE termage_static)
    termage_apply_warnings(termage_cli)
    if(MINGW)
        target_link_options(termage_cli PRIVATE -municode)
    endif()
    install(TARGETS termage_cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

install(TARGETS termage_static termage_shared termage_default termage_cpp
        EXPORT termageTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
include(CMakePackageConfigHelpers)
set(TERMAGE_CMAKE_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/termage")
configure_package_config_file(cmake/termageConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/termageConfig.cmake"
    INSTALL_DESTINATION "${TERMAGE_CMAKE_INSTALL_DIR}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/termageConfigVersion.cmake"
    VERSION "${TERMAGE_VERSION_NUMERIC}" COMPATIBILITY SameMajorVersion)
install(EXPORT termageTargets NAMESPACE termage:: DESTINATION "${TERMAGE_CMAKE_INSTALL_DIR}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/termageConfig.cmake"
              "${CMAKE_CURRENT_BINARY_DIR}/termageConfigVersion.cmake"
        DESTINATION "${TERMAGE_CMAKE_INSTALL_DIR}")
install(FILES "${TERMAGE_PUBLIC_INCLUDE_DIR}/termage.h"
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES "${TERMAGE_PUBLIC_INCLUDE_DIR}/termage_version.h"
              "${TERMAGE_VERSION_HEADER}"
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bindings/cpp/include/termage"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
        FILES_MATCHING PATTERN "*.hpp")

set(TERMAGE_LICENSE_DIR "${CMAKE_INSTALL_DATADIR}/licenses/termage")
install(FILES LICENSE licenses/THIRD_PARTY_LICENSES.txt DESTINATION "${TERMAGE_LICENSE_DIR}")

set(TERMAGE_PC_PREFIX "${CMAKE_INSTALL_PREFIX}")
set(TERMAGE_PC_LIBDIR "${CMAKE_INSTALL_LIBDIR}")
set(TERMAGE_PC_INCLUDEDIR "${CMAKE_INSTALL_INCLUDEDIR}")
if(NOT IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
    file(RELATIVE_PATH TERMAGE_PC_PREFIX
         "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/pkgconfig"
         "${CMAKE_INSTALL_PREFIX}")
    set(TERMAGE_PC_PREFIX "\${pcfiledir}/${TERMAGE_PC_PREFIX}")
    set(TERMAGE_PC_LIBDIR "\${pcfiledir}/..")
endif()
if(NOT IS_ABSOLUTE "${CMAKE_INSTALL_INCLUDEDIR}")
    set(TERMAGE_PC_INCLUDEDIR "\${prefix}/${CMAKE_INSTALL_INCLUDEDIR}")
endif()

# Relative library directories make the .pc file relocatable through pcfiledir.
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/pkgconfig/termage.pc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/termage.pc"
    @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/termage.pc"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")

if(TERMAGE_BUILD_TESTS OR TERMAGE_FUZZING OR TERMAGE_BUILD_CONFORMANCE)
    if(TERMAGE_BUILD_TESTS)
        enable_testing()
        if(TERMAGE_BUILD_CLI)
            find_package(Python3 QUIET COMPONENTS Interpreter)
            if(Python3_Interpreter_FOUND)
                add_test(NAME termage-cli
                    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/test_cli.py"
                            "$<TARGET_FILE:termage_cli>")
                if(UNIX)
                    add_test(NAME termage-installer
                        COMMAND "${Python3_EXECUTABLE}"
                                "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli/test_installer.py")
                endif()
            endif()
        endif()
        if(TERMAGE_TARGET STREQUAL "windows")
            add_test(NAME termage-version-resolver COMMAND "${Python3_EXECUTABLE}"
                     "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test-version.py")
        else()
            add_test(NAME termage-version-resolver
                     COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test-version.sh")
        endif()
    endif()
    add_subdirectory(tests)
endif()

# Optional timing harness for detection fast paths.
add_executable(probecap "${CMAKE_CURRENT_SOURCE_DIR}/tools/probecap.c")
target_link_libraries(probecap PRIVATE termage_static ${TERMAGE_MATH_LIBRARY})
if(TERMAGE_SYSTEM_CODEC_LIBRARIES)
    target_link_libraries(probecap PRIVATE ${TERMAGE_SYSTEM_CODEC_LIBRARIES})
endif()
target_include_directories(probecap PRIVATE
    ${TERMAGE_PRIVATE_INCLUDE_DIRS})
termage_apply_warnings(probecap)
set_target_properties(probecap PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

option(TERMAGE_BUILD_SAMPLES "Build C viewer samples" OFF)
if(TERMAGE_BUILD_SAMPLES)
    add_executable(showpng samples/c/showpng.c)
    target_link_libraries(showpng PRIVATE termage_static ${TERMAGE_MATH_LIBRARY})
    add_executable(gallery samples/c/gallery.c)
    target_link_libraries(gallery PRIVATE termage_static ${TERMAGE_MATH_LIBRARY})
    if(MINGW)
        target_link_options(showpng PRIVATE -municode)
        target_link_options(gallery PRIVATE -municode)
    endif()
    if(TERMAGE_TARGET STREQUAL "windows")
        add_executable(windows_smoke samples/c/windows_smoke.c)
        target_link_libraries(windows_smoke PRIVATE termage_static)
        if(MINGW)
            target_link_options(windows_smoke PRIVATE -municode)
        endif()
    endif()
endif()

if(NOT TERMAGE_TARGET STREQUAL "windows")
if(NOT TERMAGE_TARGET STREQUAL "unix_generic" OR TERMAGE_HAS_PTY)
add_executable(bench_detect "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/bench-detect.c")
target_link_libraries(bench_detect PRIVATE termage_static ${TERMAGE_MATH_LIBRARY})
if(TERMAGE_SYSTEM_CODEC_LIBRARIES)
    target_link_libraries(bench_detect PRIVATE ${TERMAGE_SYSTEM_CODEC_LIBRARIES})
endif()
target_include_directories(bench_detect PRIVATE
    ${TERMAGE_PRIVATE_INCLUDE_DIRS})
termage_apply_warnings(bench_detect)
set_target_properties(bench_detect PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/benchmarks")
endif()

add_executable(bench_render "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/bench-render.c")
target_link_libraries(bench_render PRIVATE termage_bench_static ${TERMAGE_MATH_LIBRARY})
if(TERMAGE_SYSTEM_CODEC_LIBRARIES)
    target_link_libraries(bench_render PRIVATE ${TERMAGE_SYSTEM_CODEC_LIBRARIES})
endif()
target_include_directories(bench_render PRIVATE
    "${TERMAGE_PUBLIC_INCLUDE_DIR}"
    ${TERMAGE_PRIVATE_INCLUDE_DIRS})
target_compile_definitions(bench_render PRIVATE
    TERMAGE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    TERMAGE_BENCH_INSTRUMENT=1)
termage_apply_warnings(bench_render)
set_target_properties(bench_render PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/benchmarks")

endif()

option(TERMAGE_BUILD_QUALITY "Build developer quality capture tools" OFF)
if(TERMAGE_BUILD_QUALITY)
    add_subdirectory(quality)
endif()
