cmake_minimum_required(VERSION 3.16)
project(cremacloud_wiiu LANGUAGES C CXX)

find_package(PkgConfig REQUIRED)
pkg_check_modules(CURL REQUIRED libcurl)
pkg_check_modules(SDL_TEXT REQUIRED SDL2_ttf harfbuzz libpng)

add_executable(cremacloud_wiiu main.c localization.c lan.c speedtest.c local_cache.c movement_archive.c media.c video.c ui.c file_browser.c system_inventory.c saves.c archive.c audio.c send_queue.c perf.c runtime_health.c drive.c update.c backup.c restore.c third_party/cJSON.c third_party/qrcodegen.c)
target_sources(cremacloud_wiiu PRIVATE third_party/libmocha/source/utils.cpp)
# Keep absolute workstation paths out of redistributable relink objects.
set_property(SOURCE third_party/libmocha/source/utils.cpp APPEND PROPERTY COMPILE_OPTIONS "-fmacro-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=.")
find_program(CREAM_CYGPATH cygpath)
if(CREAM_CYGPATH)
  execute_process(COMMAND "${CREAM_CYGPATH}" -m "${CMAKE_CURRENT_SOURCE_DIR}" OUTPUT_VARIABLE CREAM_NATIVE_SOURCE_PATH OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(CREAM_NATIVE_SOURCE_PATH)
    set_property(SOURCE third_party/libmocha/source/utils.cpp APPEND PROPERTY COMPILE_OPTIONS "-fmacro-prefix-map=${CREAM_NATIVE_SOURCE_PATH}=.")
  endif()
endif()

target_include_directories(cremacloud_wiiu PRIVATE third_party/libmocha/include)
# Private preview identity must not be accepted as an official catalog tag.
option(CREAM_INTERNAL_BUILD "Build local internal preview rather than public stable release" OFF)
if(CREAM_INTERNAL_BUILD)
    target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_INTERNAL_BUILD=1 CREAM_UPDATE_PUBLIC_BASE="1.4.0")
endif()
set_property(TARGET cremacloud_wiiu PROPERTY CXX_STANDARD 17)
option(CREAM_PERF "Diagnóstico de rendimiento Wii U" OFF)
option(CREAM_PERF_BASELINE "Cadencia de referencia anterior" OFF)
if(CREAM_PERF OR CREAM_PERF_BASELINE)
    target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_PERF)
endif()
if(CREAM_PERF_BASELINE)
    target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_PERF_BASELINE)
endif()
target_include_directories(cremacloud_wiiu PRIVATE ${CURL_INCLUDE_DIRS} ${SDL_TEXT_INCLUDE_DIRS})
target_compile_options(cremacloud_wiiu PRIVATE ${SDL_TEXT_CFLAGS_OTHER})

# Bundle the installed version's own notes, independently of GitHub/network.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/update.h" CC_VERSION_LINE REGEX "^#define CREAM_UPDATE_VERSION")
string(REGEX MATCH "[0-9]+[.][0-9]+[.][0-9]+(-fix[0-9]+)?" CC_VERSION "${CC_VERSION_LINE}")
set(CC_INSTALLED_NOTES "${CMAKE_CURRENT_SOURCE_DIR}/../docs/releases/wiiu-${CC_VERSION}.md")
if(NOT EXISTS "${CC_INSTALLED_NOTES}" AND NOT CC_VERSION MATCHES "-fix[0-9]+$")
    set(CC_INSTALLED_NOTES "${CMAKE_CURRENT_SOURCE_DIR}/../docs/releases/wiiu-${CC_VERSION}-fix.md")
endif()
set(CC_LAUNCHER_NAME "Cream Cloud")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/update.h" "${CC_INSTALLED_NOTES}")
if(EXISTS "${CC_INSTALLED_NOTES}")
    file(READ "${CC_INSTALLED_NOTES}" CC_NOTES_HEX LIMIT 16383 HEX)
    string(REGEX REPLACE "([0-9a-fA-F][0-9a-fA-F])" "0x\\1," CC_NOTES_BYTES "${CC_NOTES_HEX}")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/installed_update_notes.h" "static const char cc_bundled_notes[]={${CC_NOTES_BYTES}0};\n")
    target_include_directories(cremacloud_wiiu PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_BUNDLED_UPDATE_NOTES=1)
endif()
set(DRIVE_CA_FILE "${CMAKE_CURRENT_SOURCE_DIR}/content/drive-ca.pem")
target_compile_definitions(cremacloud_wiiu PRIVATE DRIVE_CA_FILE="${DRIVE_CA_FILE}")
set_source_files_properties(drive.c PROPERTIES OBJECT_DEPENDS "${DRIVE_CA_FILE}")
set(CREAM_REST_POUR_PCM "${CMAKE_CURRENT_SOURCE_DIR}/content/rest-pour.pcm")
target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_REST_POUR_PCM="${CREAM_REST_POUR_PCM}")
set_property(SOURCE audio.c APPEND PROPERTY OBJECT_DEPENDS "${CREAM_REST_POUR_PCM}")
set(CREAM_EFFECT_BANKS_PCM "${CMAKE_CURRENT_SOURCE_DIR}/sound_banks.pcm")
target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_EFFECT_BANKS_PCM="${CREAM_EFFECT_BANKS_PCM}")
set_property(SOURCE audio.c APPEND PROPERTY OBJECT_DEPENDS "${CREAM_EFFECT_BANKS_PCM}")
set(CREAM_REST_HOLD_PCM "${CMAKE_CURRENT_SOURCE_DIR}/content/rest-pour-hold.pcm")
target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_REST_HOLD_PCM="${CREAM_REST_HOLD_PCM}")
set_property(SOURCE audio.c APPEND PROPERTY OBJECT_DEPENDS "${CREAM_REST_HOLD_PCM}")
# Reuse the same bundled prerendered welcome animation used by Android and Windows.
set(CREAM_REST_ATLAS "${CMAKE_CURRENT_SOURCE_DIR}/../shared/src/commonMain/composeResources/drawable/welcome_cafe_solid.png")
if(EXISTS "${CREAM_REST_ATLAS}")
    target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_REST_ATLAS="${CREAM_REST_ATLAS}")
    set_property(SOURCE ui.c APPEND PROPERTY OBJECT_DEPENDS "${CREAM_REST_ATLAS}")
endif()
# Optional owner-only art, outside the repository/content. Leave empty for distributable builds.
set(CREAM_LOCAL_WII_POINTER "" CACHE FILEPATH "Private Wii U reference PNG; never use for a public release")
if(CREAM_LOCAL_WII_POINTER)
    if(NOT EXISTS "${CREAM_LOCAL_WII_POINTER}")
        message(FATAL_ERROR "CREAM_LOCAL_WII_POINTER does not exist")
    endif()
    file(TO_CMAKE_PATH "${CREAM_LOCAL_WII_POINTER}" CC_LOCAL_POINTER_PNG)
    target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_LOCAL_WII_POINTER="${CC_LOCAL_POINTER_PNG}")
    set_property(SOURCE ui.c APPEND PROPERTY OBJECT_DEPENDS "${CC_LOCAL_POINTER_PNG}")
    message(WARNING "Building owner-only cursor art; disable CREAM_LOCAL_WII_POINTER for distribution.")
endif()
target_link_directories(cremacloud_wiiu PRIVATE
    ${CURL_STATIC_LIBRARY_DIRS}
    ${SDL_TEXT_STATIC_LIBRARY_DIRS}
    "$ENV{DEVKITPRO}/portlibs/ppc/lib"
)
target_link_libraries(cremacloud_wiiu PRIVATE
    ${CURL_STATIC_LIBRARIES}
    ${SDL_TEXT_STATIC_LIBRARIES}
    stdc++
    brotlidec
    brotlicommon
    mbedcrypto
)
set(CREAM_FFMPEG_ROOT "" CACHE PATH "Optional Wii U FFmpeg decoder prefix")
option(CREAM_FFMPEG_AUDIO "Use AAC and resampling from a Wii U FFmpeg audio/video build" OFF)
if(CREAM_FFMPEG_ROOT)
    target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_VIDEO=1)
    target_include_directories(cremacloud_wiiu PRIVATE "${CREAM_FFMPEG_ROOT}/include")
    set(CREAM_DECODER_LIBS avformat avcodec swscale)
    if(CREAM_FFMPEG_AUDIO)
        target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_VIDEO_AUDIO=1)
        list(APPEND CREAM_DECODER_LIBS swresample)
    endif()
    list(APPEND CREAM_DECODER_LIBS avutil)
    foreach(lib IN LISTS CREAM_DECODER_LIBS)
        find_library(CREAM_FFMPEG_${lib} NAMES ${lib} PATHS "${CREAM_FFMPEG_ROOT}/lib" NO_DEFAULT_PATH REQUIRED)
        target_link_libraries(cremacloud_wiiu PRIVATE "${CREAM_FFMPEG_${lib}}")
    endforeach()
endif()
wut_create_rpx(cremacloud_wiiu)

set(CREAM_CLOUD_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../build/generated/creamCloudIcons/wiiu/icon.png")
if(NOT EXISTS "${CREAM_CLOUD_ICON}")
    set(CREAM_CLOUD_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png")
endif()
if(EXISTS "${CREAM_CLOUD_ICON}")
    target_compile_definitions(cremacloud_wiiu PRIVATE CREAM_REST_LOGO="${CREAM_CLOUD_ICON}")
    set_property(SOURCE ui.c APPEND PROPERTY OBJECT_DEPENDS "${CREAM_CLOUD_ICON}")
    # Keep the launcher title stable; version is shown inside the app.
    wut_create_wuhb(cremacloud_wiiu
        NAME "${CC_LAUNCHER_NAME}"
        SHORTNAME "${CC_LAUNCHER_NAME}"
        ICON "${CREAM_CLOUD_ICON}"
        CONTENT "${CMAKE_CURRENT_SOURCE_DIR}/content"
        OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Cream_Cloud.wuhb"
    )
endif()
