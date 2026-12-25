cmake_minimum_required(VERSION 3.21)
project(micula-MathView VERSION 0.1.0 LANGUAGES CXX)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(MICULA_SOURCE_DIR "" CACHE PATH "Local Micula checkout")
if(NOT TARGET micula::micula)
    if(MICULA_SOURCE_DIR)
        add_subdirectory("${MICULA_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/micula")
    else()
        find_package(micula CONFIG REQUIRED)
    endif()
endif()

add_library(mathview INTERFACE)
add_library(micula::MathView ALIAS mathview)
set_target_properties(mathview PROPERTIES EXPORT_NAME MathView)
target_compile_features(mathview INTERFACE cxx_std_17)
target_include_directories(mathview INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
target_link_libraries(mathview INTERFACE micula::micula)

set(fontdir "${CMAKE_INSTALL_DATADIR}/micula-MathView/fonts")
add_library(mathview-fonts INTERFACE)
add_library(micula::MathFonts ALIAS mathview-fonts)
set_target_properties(mathview-fonts PROPERTIES EXPORT_NAME MathFonts)
target_sources(mathview-fonts INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/fonts/math_fonts.rc>"
    "$<INSTALL_INTERFACE:${fontdir}/math_fonts.rc>")
target_include_directories(mathview-fonts INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/fonts>"
    "$<INSTALL_INTERFACE:${fontdir}>")

option(MATHVIEW_BUILD_EXAMPLES "Build the sample reader" OFF)
option(MATHVIEW_BUILD_TESTS "Build the standalone and Markdown checks" OFF)
if(MATHVIEW_BUILD_EXAMPLES OR MATHVIEW_BUILD_TESTS)
    enable_language(RC)
endif()
if(MATHVIEW_BUILD_EXAMPLES)
    add_executable(mathview-demo examples/math_demo.cpp)
    target_link_libraries(mathview-demo PRIVATE micula::MathView micula::MathFonts)
endif()
if(MATHVIEW_BUILD_TESTS)
    enable_testing()
    add_executable(mathview-test tests/math.cpp)
    target_link_libraries(mathview-test PRIVATE micula::MathView micula::MathFonts)
    add_test(NAME mathview-embedded COMMAND mathview-test)
    add_test(NAME mathview-files COMMAND mathview-test "${CMAKE_CURRENT_SOURCE_DIR}/fonts")
endif()

set(pkgdir "${CMAKE_INSTALL_LIBDIR}/cmake/micula-MathView")
configure_package_config_file(cmake/micula-MathView-config.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/micula-MathView-config.cmake"
    INSTALL_DESTINATION "${pkgdir}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/micula-MathView-config-version.cmake"
    COMPATIBILITY SameMinorVersion)
install(TARGETS mathview mathview-fonts EXPORT micula-MathView-targets)
install(EXPORT micula-MathView-targets NAMESPACE micula:: DESTINATION "${pkgdir}")
install(DIRECTORY include/ DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(DIRECTORY fonts/ DESTINATION "${fontdir}")
install(FILES LICENSE README.md DESTINATION "${CMAKE_INSTALL_DATADIR}/micula-MathView")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/micula-MathView-config.cmake"
              "${CMAKE_CURRENT_BINARY_DIR}/micula-MathView-config-version.cmake" DESTINATION "${pkgdir}")
