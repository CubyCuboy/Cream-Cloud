cmake_minimum_required(VERSION 3.16)
project(cremacloud_wiiu LANGUAGES C CXX)

find_package(PkgConfig REQUIRED)
pkg_check_modules(CURL REQUIRED libcurl)
pkg_check_modules(SDL_TEXT REQUIRED SDL2_ttf harfbuzz libpng)

add_executable(cremacloud_wiiu main.c lan.c media.c ui.c saves.c archive.c audio.c send_queue.c perf.c drive.c backup.c restore.c third_party/cJSON.c third_party/qrcodegen.c)
target_sources(cremacloud_wiiu PRIVATE third_party/libmocha/source/utils.cpp)
target_include_directories(cremacloud_wiiu PRIVATE third_party/libmocha/include)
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
wut_create_rpx(cremacloud_wiiu)

# Assemble only the files intended for distribution.
set(CREAM_CONTENT_DIR "${CMAKE_CURRENT_BINARY_DIR}/packaged-content")
file(MAKE_DIRECTORY "${CREAM_CONTENT_DIR}")
foreach(asset IN ITEMS drive-ca.pem button-sounds-LICENSE.txt)
    configure_file("content/${asset}" "${CREAM_CONTENT_DIR}/${asset}" COPYONLY)
endforeach()

option(CREAM_BUNDLE_LOCAL_MUSIC "Empaquetar la pista PCM local" OFF)
if(CREAM_BUNDLE_LOCAL_MUSIC)
    configure_file("content/background.pcm" "${CREAM_CONTENT_DIR}/background.pcm" COPYONLY)
else()
    file(REMOVE "${CREAM_CONTENT_DIR}/background.pcm")
endif()

wut_create_wuhb(cremacloud_wiiu
    NAME "Cream Cloud"
    SHORTNAME "Cream Cloud"
    ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
    CONTENT "${CREAM_CONTENT_DIR}"
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/Cream Cloud.wuhb"
)
