cmake_minimum_required(VERSION 3.24)
project(ExHibitHost C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

set(RUNTIME ${CMAKE_CURRENT_SOURCE_DIR}/../../../Packages/VNDegenKit/Sources/CEXHIBIT)
set(SHARED ${CMAKE_CURRENT_SOURCE_DIR}/../../Shared)

file(GLOB RUNTIME_SOURCES ${RUNTIME}/*.c)
add_library(exhibit STATIC ${RUNTIME_SOURCES} ${SHARED}/vnsjis.c)
target_include_directories(exhibit PUBLIC ${RUNTIME} ${RUNTIME}/include ${SHARED})
target_compile_options(exhibit PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function)
target_compile_definitions(exhibit PRIVATE _GNU_SOURCE)
target_link_libraries(exhibit PUBLIC m pthread)

add_executable(exrun exrun.c)
target_link_libraries(exrun PRIVATE exhibit)

include(CTest)
if(BUILD_TESTING)
  add_executable(exhibit_test exhibit_test.c)
  target_link_libraries(exhibit_test PRIVATE exhibit)
  target_compile_options(exhibit_test PRIVATE -UNDEBUG)
  target_compile_definitions(exhibit_test PRIVATE
    EX_TEST_OGG="${CMAKE_CURRENT_SOURCE_DIR}/../../../Packages/VNDegenKit/Tests/EngineNScripterTests/Fixtures/audio/tone.ogg"
    EXRUN_BIN="$<TARGET_FILE:exrun>")
  add_test(NAME exhibit COMMAND exhibit_test)
endif()
