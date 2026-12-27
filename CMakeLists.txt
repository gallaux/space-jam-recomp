cmake_minimum_required(VERSION 3.20)
project(spacejam C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")   # no Visual C++ runtime to install
option(SJ_PROFILE "Count where the game spends its polls" OFF)

set(RUNTIME ${CMAKE_SOURCE_DIR}/runtime)
set(FOLDERS machine game picture sound online app)   # what each is for: docs/how-it-works.md
set(GENERATED ${CMAKE_SOURCE_DIR}/build/gen)         # the translated game (tools/recomp.py), never in the repository

function(use_runtime target)
  list(TRANSFORM FOLDERS PREPEND ${RUNTIME}/ OUTPUT_VARIABLE dirs)
  target_include_directories(${target} PUBLIC ${dirs} ${CMAKE_SOURCE_DIR}/third_party ${GENERATED})
  if(MSVC)
    target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    target_compile_options(${target} PRIVATE /utf-8 $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
  else()   # the same results from every compiler and processor, or two computers online drift apart
    target_compile_options(${target} PRIVATE -ffp-contract=off -fwrapv -fno-strict-aliasing)
  endif()
endfunction()

# --- the translated game
file(GLOB GAME CONFIGURE_DEPENDS ${GENERATED}/*.c)
add_library(game STATIC ${GAME})
use_runtime(game)

# --- everything around it, but for the window
file(GLOB RT CONFIGURE_DEPENDS ${RUNTIME}/machine/*.c ${RUNTIME}/game/*.c ${RUNTIME}/picture/*.c ${RUNTIME}/sound/*.c
     ${RUNTIME}/online/*.c ${RUNTIME}/online/*.cpp)
if(MSVC)
  enable_language(ASM_MASM)
  list(APPEND RT ${RUNTIME}/machine/coro_win64.asm)
endif()
add_library(rt STATIC ${RT} third_party/cps2recomp/udp_socket.cpp)
use_runtime(rt)
if(WIN32)
  target_link_libraries(rt PUBLIC ws2_32 iphlpapi)
endif()
if(SJ_PROFILE)
  target_compile_definitions(rt PRIVATE SJ_PROFILE)
endif()
if(MSVC)
  # The translation is full of labels and variables that only some functions use.
  foreach(target game rt)
    target_compile_options(${target} PRIVATE
      $<$<COMPILE_LANGUAGE:C>:/GS- /we4013 /we4211 /wd4146 /wd4244 /wd4018 /wd4102 /wd4101 /wd4189 /wd4267>)
  endforeach()
endif()

function(link_game target)   # game and rt call each other
  target_link_libraries(${target} game rt game)
  if(MSVC)
    target_link_options(${target} PRIVATE /STACK:67108864)
  endif()
endfunction()

# --- the tests' program, without a window
add_executable(sj_headless ${RUNTIME}/app/headless.c)
use_runtime(sj_headless)
link_game(sj_headless)

# --- the program and its tests: SDL
find_package(SDL2 CONFIG QUIET)
if(NOT SDL2_FOUND)
  file(GLOB SDL2_DIR ${CMAKE_SOURCE_DIR}/deps/SDL2-*/cmake)
  find_package(SDL2 CONFIG REQUIRED)
endif()
file(GLOB APP CONFIGURE_DEPENDS ${RUNTIME}/app/*.c)
list(REMOVE_ITEM APP ${RUNTIME}/app/headless.c)
if(WIN32 AND EXISTS ${GENERATED}/icon.rc)   # the game's icon, from the player's disc
  enable_language(RC)
  list(APPEND APP ${GENERATED}/icon.rc)
endif()
if(MSVC)
  list(APPEND APP ${RUNTIME}/app/spacejam.manifest)
endif()
add_executable(SpaceJam WIN32 ${APP})
use_runtime(SpaceJam)
link_game(SpaceJam)
target_link_libraries(SpaceJam SDL2::SDL2main SDL2::SDL2)
set_target_properties(SpaceJam PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/build)
if(WIN32)
  add_custom_command(TARGET SpaceJam POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> ${CMAKE_SOURCE_DIR}/build)
endif()

# --- what can be tested without the game: ctest --test-dir build/out
enable_testing()
add_executable(unit ${CMAKE_SOURCE_DIR}/tests/unit.c ${RUNTIME}/app/menu_font.c ${RUNTIME}/app/settings.c)
use_runtime(unit)
link_game(unit)
target_link_libraries(unit SDL2::SDL2)
target_compile_definitions(unit PRIVATE SDL_MAIN_HANDLED)
if(WIN32)
  add_custom_command(TARGET unit POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:unit>)
endif()
add_test(NAME unit COMMAND unit WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

# --- filters: librashader and RetroArch's presets, when they are there (README)
set(FILTERS ${CMAKE_SOURCE_DIR}/deps/librashader)
if(EXISTS ${FILTERS}/shaders)
  file(COPY ${FILTERS}/shaders DESTINATION ${CMAKE_SOURCE_DIR}/build)
  file(GLOB FILTER_LIB ${FILTERS}/librashader.dll ${FILTERS}/librashader.so ${FILTERS}/librashader.dylib)
  file(COPY ${FILTER_LIB} DESTINATION ${CMAKE_SOURCE_DIR}/build)
endif()
