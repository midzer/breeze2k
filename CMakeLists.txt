cmake_minimum_required(VERSION 3.13)
project(breeze2k VERSION 0.1.0 LANGUAGES C)

option(BREEZE_GLES2 "Use OpenGL ES 2.0 instead of OpenGL 2.1 (stands in for WebGL 1)" OFF)
option(BREEZE_SANITIZE "Build with address and undefined behaviour sanitizers" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_library(breeze_options INTERFACE)
target_include_directories(breeze_options INTERFACE src)
if(NOT MSVC)
  target_compile_options(breeze_options INTERFACE -Wall -Wextra -Wshadow -Wstrict-prototypes)
  target_link_libraries(breeze_options INTERFACE m)
endif()
if(BREEZE_SANITIZE)
  target_compile_options(breeze_options INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_libraries(breeze_options INTERFACE -fsanitize=address,undefined)
endif()

# Compiles files from assets/ into the program, as declared in data/assets.h.
function(embed_assets target)
  foreach(file IN LISTS ARGN)
    get_filename_component(name ${file} NAME_WE)
    set(input ${CMAKE_CURRENT_SOURCE_DIR}/assets/${file})
    set(output ${CMAKE_CURRENT_BINARY_DIR}/assets/${name}.c)
    add_custom_command(OUTPUT ${output}
      COMMAND ${CMAKE_COMMAND} -DINPUT=${input} -DOUTPUT=${output} -DNAME=ASSET_${name}
              -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
      DEPENDS ${input} cmake/embed.cmake)
    target_sources(${target} PRIVATE ${output})
  endforeach()
endfunction()

# The simulation and its data need neither SDL nor OpenGL.
add_library(breeze_game STATIC
  src/data/fonts.c
  src/data/models.c
  src/data/tables.c
  src/data/warps.c
  src/data/waves.c
  src/data/webs.c
  src/data/wireframes.c
  src/game/effects.c
  src/game/enemies.c
  src/game/game.c
  src/game/objects.c
  src/game/player.c
  src/game/warp.c
  src/game/web.c)
target_link_libraries(breeze_game PUBLIC breeze_options)

file(GLOB_RECURSE XMP_SOURCES CONFIGURE_DEPENDS third_party/libxmp-lite/src/*.c)
add_library(xmp STATIC ${XMP_SOURCES})
target_include_directories(xmp PRIVATE third_party/libxmp-lite/src
                               PUBLIC third_party/libxmp-lite/include/libxmp-lite)
target_compile_definitions(xmp PRIVATE LIBXMP_CORE_PLAYER LIBXMP_CORE_DISABLE_IT
                               PUBLIC LIBXMP_STATIC)

if(EMSCRIPTEN)
  # SDL2 comes with Emscripten, and WebGL 1 is close to OpenGL ES 2.0.
  set(BREEZE_GLES2 ON)
  add_library(SDL2::SDL2 INTERFACE IMPORTED)
  target_compile_options(SDL2::SDL2 INTERFACE --use-port=sdl2)
  target_link_options(SDL2::SDL2 INTERFACE --use-port=sdl2)
else()
  find_package(SDL2 REQUIRED)
endif()

add_executable(breeze2k
  src/audio/audio.c
  src/audio/mixer.c
  src/front/front.c
  src/front/store.c
  src/platform/main.c
  src/platform/options.c
  src/platform/timestep.c
  src/platform/input.c
  src/platform/replay.c
  src/render/art.c
  src/render/batch.c
  src/render/cry.c
  src/render/feedback.c
  src/render/gl.c
  src/render/hud.c
  src/render/screens.c
  src/render/space.c
  src/render/warp.c
  src/render/world.c)
target_link_libraries(breeze2k PRIVATE breeze_game xmp SDL2::SDL2)
if(TARGET SDL2::SDL2main)
  target_link_libraries(breeze2k PRIVATE SDL2::SDL2main)
endif()
if(BREEZE_GLES2)
  target_compile_definitions(breeze2k PRIVATE BREEZE_GLES2)
endif()

if(EMSCRIPTEN)
  target_sources(breeze2k PRIVATE src/platform/web.c)
  set_target_properties(breeze2k PROPERTIES OUTPUT_NAME index
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/web)
  target_link_options(breeze2k PRIVATE -sENVIRONMENT=web --closure 1)
  add_custom_target(web_page ALL COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${CMAKE_CURRENT_SOURCE_DIR}/web/index.html ${CMAKE_CURRENT_SOURCE_DIR}/web/touch.js
    ${CMAKE_CURRENT_BINARY_DIR}/web)
  add_dependencies(web_page breeze2k)
endif()

embed_assets(breeze2k beasty3.cry beasty4.cry beasty6.cry beasty7.cry beasty8.cry
  effects.bin rave4.mod tune1.mod tune3.mod tune5.mod tune7.mod tune12.mod tune13.mod)

include(CTest)
if(BUILD_TESTING)
  if(EMSCRIPTEN) # the tests run in Node.js, and read files
    add_link_options(-sNODERAWFS=1 -sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB
                     -sENVIRONMENT=node)
  endif()
  add_executable(test_timestep tests/test_timestep.c src/platform/timestep.c)
  target_link_libraries(test_timestep PRIVATE breeze_options)
  add_test(NAME timestep COMMAND test_timestep)

  add_executable(test_mixer tests/test_mixer.c src/audio/mixer.c)
  target_link_libraries(test_mixer PRIVATE breeze_game)
  embed_assets(test_mixer effects.bin)
  add_test(NAME mixer COMMAND test_mixer)

  add_executable(test_game tests/test_game.c src/platform/replay.c)
  target_link_libraries(test_game PRIVATE breeze_game)
  add_test(NAME game COMMAND test_game)
  add_executable(test_front tests/test_front.c src/front/front.c src/front/store.c)
  target_link_libraries(test_front PRIVATE breeze_game)
  add_test(NAME front COMMAND test_front)

  add_executable(test_warp tests/test_warp.c)
  target_link_libraries(test_warp PRIVATE breeze_game)
  add_test(NAME warp COMMAND test_warp)
  add_test(NAME warp_gates COMMAND test_warp 0)
  add_test(NAME warp_tunnel COMMAND test_warp 1)
  add_test(NAME warp_rings COMMAND test_warp 2)
  # Later levels take longer. Run with `ctest -j` to use all processors.
  add_test(NAME levels_1_45 COMMAND test_game 1 45)
  add_test(NAME levels_46_70 COMMAND test_game 46 70)
  add_test(NAME levels_71_88 COMMAND test_game 71 88)
  add_test(NAME levels_89_99 COMMAND test_game 89 99)
  add_test(NAME levels_easy COMMAND test_game 30 60 0)
  add_test(NAME levels_hard COMMAND test_game 30 60 2)
  add_test(NAME warp_easy COMMAND test_warp 1 0)
  add_test(NAME warp_hard COMMAND test_warp 1 2)
  # Recorded games must keep ending the same way; see tests/test_game.c.
  set(REPLAYS
    start e196ca01
    middle 33190179
    late 74ca7702
    gates 12140847
    tunnel 01746a2d
    rings b54a161c)
  while(REPLAYS)
    list(GET REPLAYS 0 name)
    list(GET REPLAYS 1 hash)
    list(REMOVE_AT REPLAYS 0 1)
    add_test(NAME replay_${name} COMMAND test_game replay
             ${CMAKE_CURRENT_SOURCE_DIR}/tests/replays/${name}.brz ${hash})
  endwhile()
endif()
