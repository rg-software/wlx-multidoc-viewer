cmake_minimum_required(VERSION 3.20)
project(wlx-multidoc-viewer LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# --- mINI (INI config) ------------------------------------------------
# Header-only library (https://github.com/metayeti/mINI). On Windows it comes
# from vcpkg's pulzed-mini port (pinned to 0.9.14 in vcpkg.json); on Linux the
# 0.9.14 header is fetched at configure time into the build dir. A future bump
# MUST move both pin sites in lockstep: the vcpkg.json override (Windows) and
# MINI_COMMIT here (Linux).
if(NOT WIN32)
    set(MINI_COMMIT a1ff72e8898db8b53282e9eb7c7ec5973519787e)
    set(MINI_HEADER "${CMAKE_CURRENT_BINARY_DIR}/mini/mini/ini.h")
    file(DOWNLOAD
        "https://raw.githubusercontent.com/metayeti/mINI/${MINI_COMMIT}/src/mini/ini.h"
        "${MINI_HEADER}"
        EXPECTED_HASH SHA256=1396DB49DD4EEC37E5556341989AAEB6256FC44349D7BCB8F3E1581F277C44A3
        TLS_VERIFY ON
        STATUS MINI_DOWNLOAD_STATUS)
    list(GET MINI_DOWNLOAD_STATUS 0 MINI_DOWNLOAD_OK)
    if(NOT MINI_DOWNLOAD_OK EQUAL 0)
        list(GET MINI_DOWNLOAD_STATUS 1 MINI_DOWNLOAD_ERR)
        message(FATAL_ERROR "Failed to download mINI ${MINI_COMMIT}: ${MINI_DOWNLOAD_ERR}")
    endif()
endif()

# --- MuPDF -----------------------------------------------------------
if(WIN32)
    find_package(unofficial-libmupdf CONFIG REQUIRED)
    set(MUPDF_TARGET unofficial::libmupdf::libmupdf)
    # The Windows tree always links the pinned overlay port (1.28.x), which
    # provides every capability probed for on Linux below; record them so the
    # capability flags stay consistent across platforms.
    set(MUPDF_HAVE_STEXT_ACCURATE_BBOXES ON)
    set(MUPDF_HAVE_STYLE_DOCUMENT ON)
    set(MUPDF_HAVE_FZ_ERROR_FORMAT ON)
    set(MUPDF_HAVE_STREAM_AND_DIR ON)
else()
    # Debian/Ubuntu (and derivatives) ship libmupdf as a static archive whose
    # transitive codec/3rd-party dependencies (libmupdf-third, mujs, gumbo,
    # openjp2, jbig2dec, jpeg, zlib, freetype, ...) are carried by the
    # pkg-config --static line. CI instead builds its own shared .so via vcpkg
    # with no mupdf.pc, so that path falls through to the plain find_library
    # shared-lib discovery below. Both are exposed as an interface glue target
    # (like the PkgConfig::* targets), so consumers never see the difference.
    add_library(unofficial::libmupdf::libmupdf INTERFACE IMPORTED)
    set(MUPDF_TARGET unofficial::libmupdf::libmupdf)

    find_package(PkgConfig)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(MUPDF_PC mupdf)
    endif()

    if(MUPDF_PC_FOUND)
        # Link only the library line of `pkg-config --static`: libs and search
        # paths, never compiler flags (distro .pc files may carry -D/-I items
        # such as -DWITH_GZFILEOP that must not leak into the plugin build).
        execute_process(
            COMMAND ${PKG_CONFIG_EXECUTABLE} --libs-only-L --static mupdf
            OUTPUT_VARIABLE _MUPDF_PC_LINK_DIRS_RAW
            OUTPUT_STRIP_TRAILING_WHITESPACE)
        separate_arguments(_MUPDF_PC_LINK_DIRS UNIX_COMMAND "${_MUPDF_PC_LINK_DIRS_RAW}")
        list(TRANSFORM _MUPDF_PC_LINK_DIRS REPLACE "^-[Ll]" "")
        execute_process(
            COMMAND ${PKG_CONFIG_EXECUTABLE} --libs-only-l --static mupdf
            OUTPUT_VARIABLE _MUPDF_PC_LINK_LIBS_RAW
            OUTPUT_STRIP_TRAILING_WHITESPACE)
        separate_arguments(_MUPDF_PC_LINK_LIBS UNIX_COMMAND "${_MUPDF_PC_LINK_LIBS_RAW}")
        set_target_properties(unofficial::libmupdf::libmupdf PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${MUPDF_PC_INCLUDE_DIRS}"
            INTERFACE_LINK_DIRECTORIES "${_MUPDF_PC_LINK_DIRS}"
            INTERFACE_LINK_LIBRARIES "${_MUPDF_PC_LINK_LIBS}"
        )
    else()
        find_library(MUPDF_LIBRARY NAMES mupdf REQUIRED)
        find_path(MUPDF_INCLUDE_DIR NAMES mupdf/fitz.h REQUIRED)
        set_target_properties(unofficial::libmupdf::libmupdf PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${MUPDF_INCLUDE_DIR}"
            INTERFACE_LINK_LIBRARIES "${MUPDF_LIBRARY}"
        )
    endif()

    # Probe MuPDF capabilities that only exist in newer releases. System
    # packages span 1.21 (Debian 12) .. 1.28 (sid/CI/vcpkg), so the engines
    # degrade gracefully at a few points:
    #   FZ_STEXT_ACCURATE_BBOXES (1.25+) — tight per-glyph selection geometry;
    #   fz_style_document        (1.28+) — per-document reflowable theming;
    #   FZ_ERROR_FORMAT/SYSTEM   (1.24+) — richer fz_error codes (engine maps
    #                                     to legacy codes on older libs).
    include(CheckCSourceCompiles)
    if(MUPDF_PC_FOUND)
        set(_MUPDF_PROBE_LIBS ${_MUPDF_PC_LINK_LIBS})
    else()
        set(_MUPDF_PROBE_LIBS "${MUPDF_LIBRARY}")
    endif()
    set(CMAKE_REQUIRED_INCLUDES "${MUPDF_PC_INCLUDE_DIRS}" "${MUPDF_INCLUDE_DIR}")
    set(CMAKE_REQUIRED_LIBRARIES ${_MUPDF_PROBE_LIBS} -lpthread -ldl)
    check_c_source_compiles([=[
#include <mupdf/fitz.h>
int main(void) {
    fz_stext_options opts;
    opts.flags = FZ_STEXT_ACCURATE_BBOXES;
    (void)opts;
    return 0;
}
]=] MUPDF_HAVE_STEXT_ACCURATE_BBOXES)
    check_c_source_compiles([=[
#include <mupdf/fitz.h>
int main(void) {
    fz_style_document((fz_context*)0, (fz_document*)0, 0, "");
    return 0;
}
]=] MUPDF_HAVE_STYLE_DOCUMENT)
    check_c_source_compiles([=[
#include <mupdf/fitz.h>
int main(void) {
    int e = FZ_ERROR_FORMAT;
    (void)e;
    return 0;
}
]=] MUPDF_HAVE_FZ_ERROR_FORMAT)
    check_c_source_compiles([=[
#include <mupdf/fitz.h>
int main(void) {
    fz_archive *a = (fz_archive*)0;
    a->has_entry = 0;
    a->read_entry = 0;
    (void)fz_open_document_with_stream_and_dir((fz_context*)0, "html", (fz_stream*)0, a);
    return 0;
}
]=] MUPDF_HAVE_STREAM_AND_DIR)
    unset(CMAKE_REQUIRED_INCLUDES)
    unset(CMAKE_REQUIRED_LIBRARIES)
endif()

# Propagate the probed MuPDF capabilities to every target that links the
# engine (the plugin plus the Win32 harnesses), so gated code compiles
# identically everywhere.
set(_MUPDF_COMPILE_DEFS "")
if(MUPDF_HAVE_STEXT_ACCURATE_BBOXES)
    list(APPEND _MUPDF_COMPILE_DEFS MUPDF_HAVE_STEXT_ACCURATE_BBOXES=1)
endif()
if(MUPDF_HAVE_STYLE_DOCUMENT)
    list(APPEND _MUPDF_COMPILE_DEFS MUPDF_HAVE_STYLE_DOCUMENT=1)
endif()
if(MUPDF_HAVE_FZ_ERROR_FORMAT)
    list(APPEND _MUPDF_COMPILE_DEFS MUPDF_HAVE_FZ_ERROR_FORMAT=1)
endif()
if(MUPDF_HAVE_STREAM_AND_DIR)
    list(APPEND _MUPDF_COMPILE_DEFS MUPDF_HAVE_STREAM_AND_DIR=1)
endif()
if(_MUPDF_COMPILE_DEFS)
    set_property(TARGET unofficial::libmupdf::libmupdf APPEND PROPERTY
        INTERFACE_COMPILE_DEFINITIONS ${_MUPDF_COMPILE_DEFS})
endif()
unset(_MUPDF_COMPILE_DEFS)

# --- DjVuLibre ------------------------------------------------------
if(WIN32)
    find_package(djvulibre CONFIG REQUIRED)
    set(DJVU_TARGET djvulibre::djvulibre)
else()
    find_library(DJVULIBRE_LIBRARY NAMES djvulibre REQUIRED)
    find_path(DJVULIBRE_INCLUDE_DIR NAMES libdjvu/ddjvuapi.h REQUIRED)
    add_library(djvulibre::djvulibre UNKNOWN IMPORTED)
    set_target_properties(djvulibre::djvulibre PROPERTIES
        IMPORTED_LOCATION "${DJVULIBRE_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${DJVULIBRE_INCLUDE_DIR}"
    )
    set(DJVU_TARGET djvulibre::djvulibre)
endif()

# --- CHMLib ---------------------------------------------------------
# The upstream vcpkg port and system libchm packages ship only the header
# plus the static library (no CMake package config), so locate it manually
# and wrap it in an imported target like the fallbacks above.
find_path(CHMLIB_INCLUDE_DIR NAMES chm_lib.h REQUIRED)

# vcpkg manifests install per-config trees (${triplet}/lib and
# ${triplet}/debug/lib); plain find_library on Windows resolves to the debug
# tree, so split release/debug like LibArchive above. Linux system packages
# ship a single release libchm and no debug variant.
if(WIN32 AND VCPKG_TOOLCHAIN)
    set(_CHM_TRIPLET_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}")
    find_library(CHMLIB_LIBRARY_RELEASE NAMES chm
        HINTS "${_CHM_TRIPLET_DIR}/lib" NO_DEFAULT_PATH)
    find_library(CHMLIB_LIBRARY_DEBUG NAMES chmd chm
        HINTS "${_CHM_TRIPLET_DIR}/debug/lib" NO_DEFAULT_PATH)
    unset(_CHM_TRIPLET_DIR)
    if(NOT CHMLIB_LIBRARY_RELEASE)
        message(FATAL_ERROR "CHMLib static library not found in vcpkg tree")
    endif()
else()
    find_library(CHMLIB_LIBRARY_RELEASE NAMES chm REQUIRED)
    set(CHMLIB_LIBRARY_DEBUG "")
endif()

add_library(chmlib::chmlib UNKNOWN IMPORTED)
set_target_properties(chmlib::chmlib PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${CHMLIB_INCLUDE_DIR}")
if(CHMLIB_LIBRARY_RELEASE)
    set_target_properties(chmlib::chmlib PROPERTIES
        IMPORTED_LOCATION_RELEASE "${CHMLIB_LIBRARY_RELEASE}"
        MAP_IMPORTED_CONFIG_MINSIZE "Release"
        MAP_IMPORTED_CONFIG_RELWITHDEBINFO "Release")
endif()
if(CHMLIB_LIBRARY_DEBUG)
    set_target_properties(chmlib::chmlib PROPERTIES
        IMPORTED_LOCATION_DEBUG "${CHMLIB_LIBRARY_DEBUG}")
endif()

# --- LibArchive -----------------------------------------------------
# Reads RAR4/RAR5/7z/ZIP/TAR comic containers. Like CHMLib, neither the
# vcpkg port nor system packages ship a clean imported-target config, so
# locate the pair manually on every platform. The static archive drags its
# codec backends (lz4/xz/zstd/bzip2/openssl) plus Windows system libs along
# at link time; resolve per-config variants (vcpkg suffixes some debug libs
# with a 'd') and attach them as transitive dependencies.
find_path(LIBARCHIVE_INCLUDE_DIR NAMES archive.h REQUIRED)

if(WIN32 AND VCPKG_TOOLCHAIN)
    # Manifest mode installs per-config trees under ${VCPKG_INSTALLED_DIR}.
    set(_LA_TRIPLET_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}")
    find_library(LIBARCHIVE_LIBRARY_RELEASE NAMES archive
        HINTS "${_LA_TRIPLET_DIR}/lib" NO_DEFAULT_PATH)
    find_library(LIBARCHIVE_LIBRARY_DEBUG NAMES archived archive
        HINTS "${_LA_TRIPLET_DIR}/debug/lib" NO_DEFAULT_PATH)
    unset(_LA_TRIPLET_DIR)
    if(NOT LIBARCHIVE_LIBRARY_RELEASE)
        message(FATAL_ERROR "LibArchive static library not found in vcpkg tree")
    endif()
else()
    find_library(LIBARCHIVE_LIBRARY_RELEASE NAMES archive REQUIRED)
    set(LIBARCHIVE_LIBRARY_DEBUG "")
endif()

add_library(LibArchive::LibArchive UNKNOWN IMPORTED)
if(LIBARCHIVE_LIBRARY_RELEASE)
    set_target_properties(LibArchive::LibArchive PROPERTIES
        IMPORTED_LOCATION_RELEASE "${LIBARCHIVE_LIBRARY_RELEASE}"
        MAP_IMPORTED_CONFIG_MINSIZE "Release"
        MAP_IMPORTED_CONFIG_RELWITHDEBINFO "Release")
endif()
if(LIBARCHIVE_LIBRARY_DEBUG)
    set_target_properties(LibArchive::LibArchive PROPERTIES
        IMPORTED_LOCATION_DEBUG "${LIBARCHIVE_LIBRARY_DEBUG}")
endif()

get_filename_component(_LA_REL_DIR "${LIBARCHIVE_LIBRARY_RELEASE}" DIRECTORY)
set(_LA_DBG_DIR "${_LA_REL_DIR}/debug")
function(la_link_codec _dep)
    find_library(${_dep}_REL NAMES ${_dep}   HINTS "${_LA_REL_DIR}" NO_DEFAULT_PATH)
    find_library(${_dep}_DBG NAMES ${_dep}d ${_dep} HINTS "${_LA_DBG_DIR}" NO_DEFAULT_PATH)
    if(${_dep}_REL AND ${_dep}_DBG)
        set_property(TARGET LibArchive::LibArchive APPEND PROPERTY
            INTERFACE_LINK_LIBRARIES
            "$<IF:$<CONFIG:Debug>,${${_dep}_DBG},${${_dep}_REL}>")
    elseif(${_dep}_REL)
        set_property(TARGET LibArchive::LibArchive APPEND PROPERTY
            INTERFACE_LINK_LIBRARIES "${${_dep}_REL}")
    endif()
    unset(${_dep}_REL CACHE)
    unset(${_dep}_DBG CACHE)
endfunction()

foreach(_dep lz4 lzma zstd bz2 libssl libcrypto)
    la_link_codec(${_dep})
endforeach()
unset(_LA_REL_DIR CACHE)
unset(_LA_DBG_DIR CACHE)
if(WIN32)
    # xmllite: XAR TOC reader; crypt32/ws2_32/bcrypt: static OpenSSL backends.
    target_link_libraries(LibArchive::LibArchive INTERFACE
        xmllite crypt32 ws2_32 bcrypt)
endif()

# --- WebP / AVIF raster codecs -------------------------------------
# Direct decoders used by comic pages and standalone images. Windows gets
# static libraries from the vcpkg manifest; Linux uses the distro packages.
add_library(wlx-raster-codecs INTERFACE)
if(WIN32)
    find_package(libavif CONFIG REQUIRED)
    find_package(WebP CONFIG REQUIRED)
    target_link_libraries(wlx-raster-codecs INTERFACE
        avif
        WebP::webp
        WebP::webpdemux
    )
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBAVIF REQUIRED IMPORTED_TARGET libavif>=1.0)
    pkg_check_modules(LIBWEBP REQUIRED IMPORTED_TARGET libwebp)
    pkg_check_modules(LIBWEBPDEMUX REQUIRED IMPORTED_TARGET libwebpdemux)
    target_link_libraries(wlx-raster-codecs INTERFACE
        PkgConfig::LIBAVIF
        PkgConfig::LIBWEBP
        PkgConfig::LIBWEBPDEMUX
    )
endif()

# --- Vendored unarr (RAR4 decoder, LGPLv3) --------------------------
# Used by ComicEngine for RAR4 archives (including solid streams libarchive
# cannot decode). RAR5 and non-RAR containers stay on libarchive.
set(WLX_UNARR_DIR "${CMAKE_SOURCE_DIR}/third_party/unarr")
add_library(wlx-unarr STATIC
    ${WLX_UNARR_DIR}/common/conv.c
    ${WLX_UNARR_DIR}/common/crc32.c
    ${WLX_UNARR_DIR}/common/stream.c
    ${WLX_UNARR_DIR}/common/unarr.c
    ${WLX_UNARR_DIR}/lzmasdk/CpuArch.c
    ${WLX_UNARR_DIR}/lzmasdk/Ppmd7.c
    ${WLX_UNARR_DIR}/lzmasdk/Ppmd7Dec.c
    ${WLX_UNARR_DIR}/lzmasdk/Ppmd7aDec.c
    ${WLX_UNARR_DIR}/rar/filter-rar.c
    ${WLX_UNARR_DIR}/rar/huffman-rar.c
    ${WLX_UNARR_DIR}/rar/parse-rar.c
    ${WLX_UNARR_DIR}/rar/rar.c
    ${WLX_UNARR_DIR}/rar/rarvm.c
    ${WLX_UNARR_DIR}/rar/uncompress-rar.c
)
target_include_directories(wlx-unarr PUBLIC "${WLX_UNARR_DIR}")
target_compile_features(wlx-unarr PRIVATE c_std_99)
if(MSVC)
    target_compile_options(wlx-unarr PRIVATE /w)
else()
    target_compile_options(wlx-unarr PRIVATE -w)
endif()

# --- Platform-specific Qt -------------------------------------------
if(WIN32)
    find_package(Qt6 REQUIRED COMPONENTS Core Gui)
else()
    find_package(Qt6 REQUIRED COMPONENTS Widgets PrintSupport)
    set(CMAKE_AUTOMOC ON)
endif()

# --- Embed the toolbar icon font (Material Symbols Outlined). -----------------
# A variable TTF is turned into a byte-array header at configure time so the
# plugin needs no runtime asset file on either platform.
set(MS_FONT_SRC "${CMAKE_SOURCE_DIR}/assets/MaterialSymbolsOutlined.ttf")
set(MS_FONT_HEADER "${CMAKE_CURRENT_BINARY_DIR}/material_symbols_fontdata.h")
add_custom_command(
    OUTPUT "${MS_FONT_HEADER}"
    COMMAND ${CMAKE_COMMAND}
        -DIN=${MS_FONT_SRC} -DOUT=${MS_FONT_HEADER} -DVARNAME=MaterialSymbolsTtf
        -P ${CMAKE_SOURCE_DIR}/cmake/embed_font.cmake
    DEPENDS "${MS_FONT_SRC}"
    VERBATIM
)

# --- Library ---------------------------------------------------------
add_library(wlx-multidoc-viewer SHARED
    src/plugin.cpp
    src/pluginconfig.cpp
    src/formatdispatcher.cpp
    src/mupdfengine.cpp
    src/djvuengine.cpp
    src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/fb2zipengine.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/imagefolder.cpp
    src/viewercontroller.cpp
    src/favorites.cpp
    src/textselection.cpp
    src/searchcontroller.cpp
    src/toolbar.cpp
    src/toolbar_icons.cpp
    src/printcoordinator.cpp
)

if(NOT WIN32)
    target_sources(wlx-multidoc-viewer PRIVATE
        src/viewer.cpp
        src/toolbar_qt.cpp
        src/sidebar_qt.cpp
        src/print_qt.cpp
    )
else()
    target_sources(wlx-multidoc-viewer PRIVATE
        src/viewer_win32.cpp
        src/toolbar_win32.cpp
        src/sidebar_win32.cpp
        src/print_win32.cpp
        src/version.rc
    )
endif()

add_custom_target(material_symbols_font_header DEPENDS "${MS_FONT_HEADER}")

target_include_directories(wlx-multidoc-viewer PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
if(NOT WIN32)
    target_include_directories(wlx-multidoc-viewer PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/mini")
endif()
add_dependencies(wlx-multidoc-viewer material_symbols_font_header)

if(WIN32)
    target_link_libraries(wlx-multidoc-viewer
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )
else()
    target_link_libraries(wlx-multidoc-viewer
        Qt6::Widgets
        Qt6::PrintSupport
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )
endif()

set_target_properties(wlx-multidoc-viewer PROPERTIES
    PREFIX ""
    OUTPUT_NAME "MultidocViewer"
)

# Lister plugin destination for Double Commander: <prefix>/share/doublecmd/plugins/multidoc
include(GNUInstallDirs)
install(TARGETS wlx-multidoc-viewer
        LIBRARY DESTINATION ${CMAKE_INSTALL_DATADIR}/doublecmd/plugins/multidoc)

# Shipped templates read from the plugin's own directory: multidocviewer.ini
# (settings) and chm.css (default CHM stylesheet). The settings template is
# installed/staged as multidocviewer.ini.sample (never a live .ini) so
# updating the plugin cannot overwrite a user's customized INI.
install(FILES "${CMAKE_SOURCE_DIR}/assets/multidocviewer.ini"
        RENAME multidocviewer.ini.sample
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doublecmd/plugins/multidoc)
install(FILES "${CMAKE_SOURCE_DIR}/assets/chm.css"
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doublecmd/plugins/multidoc)
add_custom_command(TARGET wlx-multidoc-viewer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/assets/multidocviewer.ini"
        "$<TARGET_FILE_DIR:wlx-multidoc-viewer>/multidocviewer.ini.sample"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/assets/chm.css"
        "$<TARGET_FILE_DIR:wlx-multidoc-viewer>/chm.css"
    VERBATIM)

if(WIN32)
    # Total Commander loads the 64-bit build as .wlx64 and the 32-bit build as
    # .wlx, so pick the suffix from pointer size, not just the platform.
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set_target_properties(wlx-multidoc-viewer PROPERTIES SUFFIX ".wlx64")
    else()
        set_target_properties(wlx-multidoc-viewer PROPERTIES SUFFIX ".wlx")
    endif()
    target_compile_definitions(wlx-multidoc-viewer PRIVATE WLX_MULTIDOC_VIEWER_EXPORTS)
elseif(APPLE)
    set_target_properties(wlx-multidoc-viewer PROPERTIES SUFFIX ".wlx")
else()
    set_target_properties(wlx-multidoc-viewer PROPERTIES SUFFIX ".wlx64")
endif()

option(WLX_BUILD_HARNESS "Build the Win32 drag-test harness executable" OFF)
if(WLX_BUILD_HARNESS AND WIN32)
    add_executable(harness-win
        tests/harness_win.cpp
        src/viewer_win32.cpp
        src/pluginconfig.cpp
        src/toolbar_win32.cpp
        src/sidebar_win32.cpp
        src/viewercontroller.cpp
        src/favorites.cpp
        src/textselection.cpp
        src/formatdispatcher.cpp
        src/mupdfengine.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/fb2zipengine.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/imagefolder.cpp
        src/searchcontroller.cpp
        src/toolbar.cpp
        src/toolbar_icons.cpp
        src/printcoordinator.cpp
        src/print_win32.cpp
    )
    target_include_directories(harness-win PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    add_dependencies(harness-win material_symbols_font_header)
    target_link_libraries(harness-win
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    add_executable(harness-scroll
        tests/harness_scroll.cpp
        src/viewer_win32.cpp
        src/pluginconfig.cpp
        src/toolbar_win32.cpp
        src/sidebar_win32.cpp
        src/viewercontroller.cpp
        src/favorites.cpp
        src/textselection.cpp
        src/formatdispatcher.cpp
        src/mupdfengine.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/fb2zipengine.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/imagefolder.cpp
        src/searchcontroller.cpp
        src/toolbar.cpp
        src/toolbar_icons.cpp
        src/printcoordinator.cpp
        src/print_win32.cpp
    )
    target_include_directories(harness-scroll PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    add_dependencies(harness-scroll material_symbols_font_header)
    target_link_libraries(harness-scroll
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Paged per-unit fit refit + one-tap PgUp/PgDn harness
    # (fix-refit-fit-zoom-on-navigation).
    add_executable(harness-refit
        tests/harness_refit.cpp
        src/viewer_win32.cpp
        src/pluginconfig.cpp
        src/toolbar_win32.cpp
        src/sidebar_win32.cpp
        src/viewercontroller.cpp
        src/favorites.cpp
        src/textselection.cpp
        src/formatdispatcher.cpp
        src/mupdfengine.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/fb2zipengine.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/imagefolder.cpp
        src/searchcontroller.cpp
        src/toolbar.cpp
        src/toolbar_icons.cpp
        src/printcoordinator.cpp
        src/print_win32.cpp
    )
    target_include_directories(harness-refit PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    add_dependencies(harness-refit material_symbols_font_header)
    target_link_libraries(harness-refit
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless MOBI cover-page smoke harness (add-mobi-cover-page).
    add_executable(harness-mobi
        tests/harness_mobi.cpp
        src/formatdispatcher.cpp
        src/mupdfengine.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/fb2zipengine.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-mobi PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(harness-mobi
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless hyperlink-extraction harness (add-hyperlink-navigation): verifies
    # internal/external/anchor links from a linked PDF and a linked CHM.
    add_executable(harness-links
        tests/harness_links.cpp
        src/mupdfengine.cpp
        src/chmengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-links PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(harness-links
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless FB2-in-zip harness (issue #18): verifies that a .fb2.zip opens
    # (via the dispatcher) with the FB2 text/pages intact and that every other
    # zip is skipped cleanly (open() returns false so ListLoad can return 0).
    add_executable(harness-fb2zip
        tests/harness_fb2zip.cpp
        src/formatdispatcher.cpp
        src/fb2zipengine.cpp
        src/mupdfengine.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-fb2zip PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(harness-fb2zip
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless tolerant-FB2-open harness: verifies in-memory repair of broken
    # XML attributes (l:href=="...") on file and archive paths, phase-1-only
    # opens for valid FB2, and clean decline of 0-page documents.
    add_executable(harness-fb2repair
        tests/harness_fb2repair.cpp
        src/fb2zipengine.cpp
        src/mupdfengine.cpp
        src/naturalsort.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-fb2repair PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-fb2repair
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless ICC color-management smoke harness (add-icc-color-management).
    add_executable(harness-icc
        tests/harness_icc.cpp
        src/mupdfengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-icc PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-icc
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless theme/palette resolution harness (viewer-theme). Qt Core only —
    # it exercises viewer_settings.h without touching the viewers.
    add_executable(harness-theme
        tests/harness_theme.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-theme PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-theme
        Qt6::Core
    )

    # Headless document-body transform harness (theme-document-body).
    add_executable(harness-document-theme
        tests/harness_document_theme.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-document-theme PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-document-theme
        Qt6::Core
        Qt6::Gui
    )

    # Headless reflowable-document theming check (theme-document-body, D2).
    add_executable(harness-reflow
        tests/harness_reflow.cpp
        src/mupdfengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-reflow PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-reflow
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        LibArchive::LibArchive
    )

    # Headless system-font fallback check: font-less CJK documents must
    # render real glyphs (not tofu) via the hooks in src/systemfonts.h.
    add_executable(harness-cjkfallback
        tests/harness_cjkfallback.cpp
        src/mupdfengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-cjkfallback PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-cjkfallback
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        LibArchive::LibArchive
    )

    # Headless EPUB reflow-baseline harness (improve-epub-reflow-baseline):
    # long pre/code/unbreakable-token wrapping and whole-image pagination.
    add_executable(harness-epub-reflow
        tests/harness_epub_reflow.cpp
        src/mupdfengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-epub-reflow PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-epub-reflow
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        LibArchive::LibArchive
    )

    # Headless reflowable page-count/sidebar harness: verifies the page count
    # survives the theme-stylesheet relayout (stale-count regression).
    add_executable(harness-epub-count
        tests/harness_epub_count.cpp
        src/mupdfengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-epub-count PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-epub-count
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        LibArchive::LibArchive
    )

    # Headless phrase-search harness (fix-reflow-phrase-search): multi-word
    # search over reflowable text must match within a single visual line.
    add_executable(harness-search
        tests/harness_search.cpp
        src/mupdfengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-search PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-search
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        LibArchive::LibArchive
    )

    # Headless issue-#21 EPUB repro harness: links / strictness / stray .txt.
    add_executable(harness-epub21
        tests/harness_epub21.cpp
        src/mupdfengine.cpp
        src/pluginconfig.cpp
        src/viewercontroller.cpp
        src/favorites.cpp
        src/imagefolder.cpp
        src/naturalsort.cpp
        src/searchcontroller.cpp
        src/textselection.cpp
        src/formatdispatcher.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/fb2zipengine.cpp
        src/imageengine.cpp
    )
    target_include_directories(harness-epub21 PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-epub21
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless outline-destination harness (fix-epub-outline-navigation):
    # verifies that EPUB table-of-contents entries (nav document and NCX)
    # resolve to real pages, that a fragment target carries an in-page anchor,
    # and that the sidebar hands the destination to the controller.
    add_executable(harness-epub-toc
        tests/harness_epub_toc.cpp
        src/mupdfengine.cpp
        src/pluginconfig.cpp
        src/viewercontroller.cpp
        src/favorites.cpp
        src/imagefolder.cpp
        src/naturalsort.cpp
        src/searchcontroller.cpp
        src/textselection.cpp
        src/formatdispatcher.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/fb2zipengine.cpp
        src/imageengine.cpp
    )
    target_include_directories(harness-epub-toc PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-epub-toc
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless favorites-store harness (add-favorites): toggle semantics,
    # per-document independence, disk round-trip, write debouncing.
    add_executable(harness-favorites
        tests/harness_favorites.cpp
        src/favorites.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-favorites PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-favorites
        Qt6::Core
    )

    # Headless startup view-state harness (issue #11 ini settings).
    # Exercises the [Viewer] PagedMode/FitMode keys via viewer_settings.h AND
    # the real ViewerController: the seeded mode must survive the close-before-
    # open the viewers use (regression for "PagedMode=true does not start the
    # viewer in paged mode").
    add_executable(harness-startup
        tests/harness_startup.cpp
        src/pluginconfig.cpp
        src/viewercontroller.cpp
        src/favorites.cpp
        src/imagefolder.cpp
        src/naturalsort.cpp
        src/searchcontroller.cpp
        src/textselection.cpp
    )
    target_include_directories(harness-startup PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-startup
        Qt6::Core
        Qt6::Gui
    )

    # Headless plugin-config layering harness (preserve-ini-on-update): the
    # shipped .sample template is the fallback layer, the user .ini overlays
    # it key by key, missing keys stay empty for the hardcoded read-site
    # defaults. Each scenario runs in a spawned child (config caches per
    # process); the parent stages scratch files next to the exe.
    add_executable(harness-pluginconfig
        tests/harness_pluginconfig.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-pluginconfig PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-pluginconfig
        Qt6::Core
        Qt6::Gui
    )

    # Headless find-box/search-sync harness (fix-find-box-search-sync,
    # issue #12): real ToolbarPresenter + fake ToolbarBackend + real
    # ViewerController over a fake searchable engine. Verifies find-control
    # enablement follows box contents, Prev/Next initiate a search when no
    # query is active (and only navigate when one is), edits invalidate
    # highlights/count, zero-match terms do not re-scan, and the match-case /
    # document-load semantics.
    add_executable(harness-findbox
        tests/harness_findbox.cpp
        src/pluginconfig.cpp
        src/viewercontroller.cpp
        src/favorites.cpp
        src/imagefolder.cpp
        src/naturalsort.cpp
        src/searchcontroller.cpp
        src/textselection.cpp
        src/toolbar.cpp
    )
    target_include_directories(harness-findbox PRIVATE src
        "${CMAKE_CURRENT_BINARY_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/include")
    target_link_libraries(harness-findbox
        Qt6::Core
        Qt6::Gui
    )

    # Headless comic archive fatal-enumeration harness: verifies a corrupt
    # archive that fails mid-header-walk is declined (zero pages) instead of
    # opening as a partial one-page comic, while a valid CBZ keeps its pages.
    add_executable(harness-comic-errors
        tests/harness_comic_errors.cpp
        src/formatdispatcher.cpp
        src/fb2zipengine.cpp
        src/mupdfengine.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-comic-errors PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(harness-comic-errors
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless cross-container comic harness (unify-comic-archive-engine):
    # same page set in CBZ/CBR/CB7 must give identical page counts, dimensions,
    # and pixels; .zip remains with Fb2ZipEngine; dimensions come from headers.
    add_executable(harness-comic-unify
        tests/harness_comic_unify.cpp
        src/formatdispatcher.cpp
        src/fb2zipengine.cpp
        src/mupdfengine.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-comic-unify PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(harness-comic-unify
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless ComicInfo harness (add-comicinfo-outline-metadata): metadata
    # and bookmark outline across CBZ/CBR/CB7, fail-soft on absent/malformed.
    add_executable(harness-comicinfo
        tests/harness_comicinfo.cpp
        src/viewercontroller.cpp
        src/favorites.cpp
        src/imagefolder.cpp
        src/searchcontroller.cpp
        src/textselection.cpp
        src/formatdispatcher.cpp
        src/fb2zipengine.cpp
        src/mupdfengine.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-comicinfo PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(harness-comicinfo
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless WebP/AVIF harness (add-webp-avif-image-support): shared codec
    # dimensions/pixels, standalone routing/rendering, folder scanning, and
    # corrupt-file decline.
    add_executable(harness-modern-images
        tests/harness_modern_images.cpp
        src/formatdispatcher.cpp
        src/fb2zipengine.cpp
        src/mupdfengine.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/imagefolder.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-modern-images PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(harness-modern-images
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )

    # Headless solid-RAR4 harness (add-solid-rar-support): unarr-backed solid
    # and non-solid RAR4 fixtures, Unicode paths, header probing, and corrupt
    # archive decline.
    add_executable(harness-solid-rar
        tests/harness_solid_rar.cpp
        src/formatdispatcher.cpp
        src/fb2zipengine.cpp
        src/mupdfengine.cpp
        src/djvuengine.cpp
        src/chmengine.cpp
        src/comicengine.cpp
        src/rararchive.cpp
        src/comicimage.cpp
        src/rastercodec.cpp
        src/naturalsort.cpp
        src/imageengine.cpp
        src/imagefolder.cpp
        src/pluginconfig.cpp
    )
    target_include_directories(harness-solid-rar PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(harness-solid-rar
        Qt6::Core
        Qt6::Gui
        ${MUPDF_TARGET}
        wlx-raster-codecs
        wlx-unarr
        ${DJVU_TARGET}
        LibArchive::LibArchive
        chmlib::chmlib
    )
endif()
