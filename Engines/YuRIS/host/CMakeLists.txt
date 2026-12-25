# Linux test host for VNDegen's YU-RIS runtime. Builds the runtime from its SwiftPM target's sources
# (Packages/VNDegenKit/Sources/CYuRIS) with the shared font code, and the tools that run games headless or in an SDL
# window. Not part of the app.
cmake_minimum_required(VERSION 3.24)
project(YuRISHost C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

set(RUNTIME ${CMAKE_CURRENT_SOURCE_DIR}/../../../Packages/VNDegenKit/Sources/CYuRIS)
set(SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../../Shared)

find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)
set(LIBS ${SHARED}/third_party)
file(GLOB VIDEO_SOURCES ${LIBS}/ogg/src/*.c ${LIBS}/theora/lib/*.c ${LIBS}/opus/celt/*.c ${LIBS}/opus/silk/*.c
     ${LIBS}/opus/src/*.c)
add_library(vnvideo STATIC ${SHARED}/vnvideo.c ${VIDEO_SOURCES})
target_include_directories(vnvideo PUBLIC ${SHARED} PRIVATE ${LIBS}/ogg/include ${LIBS}/theora/include ${LIBS}/opus
                           ${LIBS}/opus/include ${LIBS}/opus/celt ${LIBS}/opus/silk)
target_compile_definitions(vnvideo PRIVATE HAVE_CONFIG_H)
target_compile_options(vnvideo PRIVATE -O2 -w)
target_link_libraries(vnvideo PUBLIC m pthread)

file(GLOB RUNTIME_SOURCES ${RUNTIME}/*.c)
add_library(yuris STATIC ${RUNTIME_SOURCES} ${SHARED}/vnfont.c ${SHARED}/vnsjis.c)
target_include_directories(yuris PUBLIC ${RUNTIME} ${RUNTIME}/include ${SHARED})
target_compile_options(yuris PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function)
target_link_libraries(yuris PUBLIC vnvideo ZLIB::ZLIB Threads::Threads m)

add_executable(yrrun yrrun.c)
target_link_libraries(yrrun PRIVATE yuris)
target_compile_definitions(yrrun PRIVATE YR_FONTS_DIR="${SHARED}/fonts")

find_package(SDL2 CONFIG)
if(SDL2_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/yrplay.c)
  add_executable(yrplay yrplay.c)
  target_link_libraries(yrplay PRIVATE yuris SDL2::SDL2)
  target_compile_definitions(yrplay PRIVATE YR_FONTS_DIR="${SHARED}/fonts")
endif()

add_executable(yrdis yrdis.c)
target_link_libraries(yrdis PRIVATE yuris)

include(CTest)
if(BUILD_TESTING)
  add_executable(sysvar_test sysvar_test.c)
  target_link_libraries(sysvar_test PRIVATE yuris)
  target_compile_options(sysvar_test PRIVATE -UNDEBUG)
  add_test(NAME sysvar COMMAND sysvar_test)

  add_executable(yuris_test yuris_test.c)
  target_link_libraries(yuris_test PRIVATE yuris)
  target_compile_options(yuris_test PRIVATE -UNDEBUG)
  target_compile_definitions(yuris_test PRIVATE YR_FONTS_DIR="${SHARED}/fonts" YR_TESTDATA_DIR="${SHARED}/testdata" YRRUN_PATH="$<TARGET_FILE:yrrun>")
  add_test(NAME yuris COMMAND yuris_test)
endif()
