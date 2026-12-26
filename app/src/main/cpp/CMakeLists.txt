cmake_minimum_required(VERSION 3.20)
project(helix LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Le menu montre les nouveautés de la version installée : le journal est compilé avec l'appli.
set(HELIX_CHANGELOG ${CMAKE_CURRENT_SOURCE_DIR}/../../../../CHANGELOG.md)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${HELIX_CHANGELOG})
file(READ ${HELIX_CHANGELOG} HELIX_CHANGELOG_TEXT)
configure_file(core/changelog_text.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/changelog_text.cpp @ONLY)

# Tout ce qui ne dépend pas d'Android : compilable et testable aussi sur PC.
add_library(helix_core STATIC
    app/app.cpp
    app/click_feedback.cpp
    app/panel_dock.cpp
    app/picture_store.cpp
    app/placement.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/changelog_text.cpp
    core/changelog.cpp
    core/config.cpp
    core/config_store.cpp
    core/duration.cpp
    core/pauses.cpp
    core/picture.cpp
    core/screen_text.cpp
    core/update_flow.cpp
    core/version.cpp
    core/video_plan.cpp
    engine/click_engine.cpp
    engine/click_plan.cpp
    engine/color_watch.cpp
    engine/gesture_batch.cpp
    engine/image_search.cpp
    engine/image_watch.cpp
    engine/planner.cpp
    engine/planner_direct.cpp
    engine/scenario_runner.cpp
    engine/swipe_path.cpp
    engine/text_watch.cpp
    gfx/canvas.cpp
    gfx/text.cpp
    i18n/strings.cpp
    ui/banner_view.cpp
    ui/crop_view.cpp
    ui/cursor_mark.cpp
    ui/cursor_view.cpp
    ui/home_view.cpp
    ui/icons.cpp
    ui/logo.cpp
    ui/painter.cpp
    ui/panel_view.cpp
    ui/pick_bar.cpp
    ui/picker_view.cpp
    ui/scroller.cpp
    ui/text_pick_view.cpp
    ui/tool_grid.cpp
    ui/trajectory.cpp
    ui/update_dialog.cpp
    ui/menu/clicker_page.cpp
    ui/menu/color_page.cpp
    ui/menu/condition_rows.cpp
    ui/menu/cursor_page.cpp
    ui/menu/general_page.cpp
    ui/menu/host.cpp
    ui/menu/menu_view.cpp
    ui/menu/notes_page.cpp
    ui/menu/number_page.cpp
    ui/menu/profiles_page.cpp
    ui/menu/row_view.cpp
    ui/menu/scenario_page.cpp
    ui/menu/segments.cpp
    ui/menu/tool_pages.cpp)
target_compile_features(helix_core PUBLIC cxx_std_20)
target_include_directories(helix_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(NOT MSVC)  # Visual Studio ne sert qu'à chercher les erreurs de mémoire : voir docs/ARCHITECTURE.md.
    target_compile_options(helix_core PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
endif()

if(ANDROID)
    # Le rendu se fait au processeur : optimisé même en debug pour rester fluide.
    target_compile_options(helix_core PRIVATE -O3)
    set_target_properties(helix_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

    add_library(helix SHARED
        android/image_file.cpp
        android/jni_bridge.cpp
        android/jvm.cpp
        android/mp4_file.cpp
        android/screen_recorder.cpp
        android/sound_source.cpp)
    target_compile_options(helix PRIVATE -Wall -Wextra -Wpedantic -Wshadow -fvisibility=hidden)
    # Pages mémoire de 16 Ko : exigé par les appareils récents sous Android 15 et plus.
    target_link_options(helix PRIVATE
        -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384)
    target_link_libraries(helix PRIVATE helix_core android jnigraphics log mediandk)
endif()
