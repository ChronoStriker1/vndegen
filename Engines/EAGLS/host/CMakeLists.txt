cmake_minimum_required(VERSION 3.24)
project(EAGLSHost C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

set(RUNTIME ${CMAKE_CURRENT_SOURCE_DIR}/../../../Packages/VNDegenKit/Sources/CEAGLS)
set(SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../../Shared)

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
add_library(eagls STATIC ${RUNTIME_SOURCES} ${SHARED}/vnfont.c ${SHARED}/vnsjis.c)
target_include_directories(eagls PUBLIC ${RUNTIME} ${RUNTIME}/include ${SHARED})
target_compile_options(eagls PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function)
target_compile_definitions(eagls PRIVATE _GNU_SOURCE)
target_link_libraries(eagls PUBLIC vnvideo m pthread)

add_executable(egrun egrun.c)
target_link_libraries(egrun PRIVATE eagls)
target_compile_definitions(egrun PRIVATE EG_FONTS_DIR="${SHARED}/fonts")

include(CTest)
if(BUILD_TESTING)
  add_executable(eagls_test eagls_test.c)
  target_link_libraries(eagls_test PRIVATE eagls)
  target_compile_options(eagls_test PRIVATE -UNDEBUG)
  target_compile_definitions(eagls_test PRIVATE EG_FONTS_DIR="${SHARED}/fonts" EG_TEST_DATA="${SHARED}/testdata")
  add_test(NAME eagls COMMAND eagls_test)
endif()

find_package(SDL2 CONFIG)
if(SDL2_FOUND)
  add_executable(egplay egplay.c)
  target_link_libraries(egplay PRIVATE eagls SDL2::SDL2)
  target_compile_definitions(egplay PRIVATE EG_FONTS_DIR="${SHARED}/fonts")
endif()
