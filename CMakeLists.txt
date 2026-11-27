cmake_minimum_required(VERSION 3.21)
project(Sealer LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "This release of Sealer targets Windows.")
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
find_program(GO_EXECUTABLE NAMES go REQUIRED)

add_executable(Sealer WIN32 app/main.cpp)
target_compile_features(Sealer PRIVATE cxx_std_17)
target_link_libraries(Sealer PRIVATE Qt6::Widgets)
if(MSVC)
    target_compile_options(Sealer PRIVATE /utf-8)
endif()

add_custom_target(sealer_core ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Sealer>"
    COMMAND ${CMAKE_COMMAND} -E env CGO_ENABLED=0
        "${GO_EXECUTABLE}" build -mod=readonly -trimpath
        -o "$<TARGET_FILE_DIR:Sealer>/sealer-core.exe" .
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/core"
    VERBATIM
)
add_dependencies(Sealer sealer_core)

include(CTest)
if(BUILD_TESTING)
    add_executable(SealerTests app/settings_test.cpp)
    target_compile_features(SealerTests PRIVATE cxx_std_17)
    target_link_libraries(SealerTests PRIVATE Qt6::Widgets)
    if(MSVC)
        target_compile_options(SealerTests PRIVATE /utf-8)
    endif()
    add_test(NAME settings_and_time COMMAND SealerTests -platform offscreen)
endif()
