# Tests et aperçu sur PC, sans Android : même code C++ que l'appli.
cmake_minimum_required(VERSION 3.20)
project(helix_tests LANGUAGES CXX)

enable_testing()
add_subdirectory(../app/src/main/cpp helix)

foreach(module core update image text scenario engine menu views app)
    add_executable(test_${module} test_${module}.cpp)
    target_include_directories(test_${module} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(test_${module} PRIVATE helix_core)
endforeach()

# Suites lentes découpées en parts, à lancer ensemble avec « ctest -j ».
foreach(suite core:1 update:1 image:2 text:1 scenario:1 engine:4 menu:1 views:2 app:4)
    string(REPLACE ":" ";" suite ${suite})
    list(GET suite 0 module)
    list(GET suite 1 parts)
    foreach(part RANGE 1 ${parts})
        add_test(NAME ${module}_${part} COMMAND test_${module} --part ${part}/${parts})
    endforeach()
endforeach()

if(WIN32)
    add_executable(preview preview.cpp)
    target_link_libraries(preview PRIVATE helix_core gdi32)
    target_compile_definitions(preview PRIVATE
        HELIX_FONTS="${CMAKE_CURRENT_SOURCE_DIR}/../app/src/main/assets/fonts")
endif()
