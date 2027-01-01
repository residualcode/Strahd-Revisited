cmake_minimum_required(VERSION 3.20)
project(MistEngine VERSION 0.3.0 LANGUAGES C)
message(STATUS "MistEngine v${PROJECT_VERSION}-beta.2 - Kingdoms in the Mist")

find_package(SDL3 3.4 CONFIG REQUIRED)
add_executable(strahd-revisited src/main.c src/game_data.c src/original_tables.c src/world_state.c src/door_geometry.c src/scene.c src/campaign.c src/npc.c src/dialogue.c src/hud.c src/save.c src/audio.c src/xmidi.c src/music.c src/roland.c src/cinematic.c src/intro.c src/menu.c src/classic_input.c src/setup.c src/branding.c
  src/men_data.c src/men_events.c src/men_final.c src/men_main.c src/men_map.c
  src/men_movie.c src/men_patrol.c src/men_play.c src/men_render.c src/men_story.c
  src/men_ui.c src/men_underdark.c src/stone.c src/stone_battle.c src/stone_combat.c
  src/stone_create.c src/stone_finale.c src/stone_map.c src/stone_movie.c src/stone_ra.c
  src/stone_render.c src/stone_save.c src/stone_talk.c src/stone_temple.c src/stone_village.c
  src/stone_world.c src/unified.c
  vendor/emu8950/emu8950.c vendor/emu8950/emuadpcm.c)
set_target_properties(strahd-revisited PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED YES)
target_link_libraries(strahd-revisited PRIVATE SDL3::SDL3)
foreach(effect woodland-rain.wav midnight-bell.wav)
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/${effect}")
    message(FATAL_ERROR "Missing required effect ${effect}")
  else()
    add_custom_command(TARGET strahd-revisited POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              "${CMAKE_CURRENT_SOURCE_DIR}/assets/${effect}"
              "$<TARGET_FILE_DIR:strahd-revisited>/${effect>")
  endif()
endforeach()
if(WIN32)
  set_target_properties(strahd-revisited PROPERTIES WIN32_EXECUTABLE TRUE)
  if(MSVC)
    target_link_options(strahd-revisited PRIVATE /ENTRY:mainCRTStartup)
  endif()
  enable_language(RC)
  target_sources(strahd-revisited PRIVATE branding/MistEngine.rc)
  target_include_directories(strahd-revisited PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/branding")
  set_source_files_properties(branding/MistEngine.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/branding/MistEngine.ico")
endif()
if(APPLE)
  option(MISTENGINE_APP_BUNDLE "Build a macOS application bundle" OFF)
  if(MISTENGINE_APP_BUNDLE)
    target_sources(strahd-revisited PRIVATE branding/MistEngine.icns)
    set_source_files_properties(branding/MistEngine.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(strahd-revisited PROPERTIES MACOSX_BUNDLE TRUE
      MACOSX_BUNDLE_ICON_FILE MistEngine.icns MACOSX_BUNDLE_GUI_IDENTIFIER local.strahd.revisited)
  endif()
  enable_language(OBJC)
  target_sources(strahd-revisited PRIVATE src/setup_macos.m)
  option(MISTENGINE_FOREST_PROBE "Build the M009A Metal sprite experiment" OFF)
  if(MISTENGINE_FOREST_PROBE)
    target_sources(strahd-revisited PRIVATE src/metal_sprites.m)
    target_compile_definitions(strahd-revisited PRIVATE MIST_METAL)
    find_library(METAL_FRAMEWORK Metal REQUIRED)
    target_link_libraries(strahd-revisited PRIVATE ${METAL_FRAMEWORK})
  endif()
  target_compile_definitions(strahd-revisited PRIVATE MISTENGINE_COCOA_EDIT_MENU)
  find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
  target_link_libraries(strahd-revisited PRIVATE ${APPKIT_FRAMEWORK})
endif()
if(UNIX AND NOT APPLE)
  target_link_libraries(strahd-revisited PRIVATE m)
endif()
