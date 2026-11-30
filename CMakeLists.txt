cmake_minimum_required(VERSION 3.16)
project(QDeb VERSION 1.0.0 LANGUAGES CXX)

include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets)

qt_standard_project_setup()

set(QDEB_SOURCES
    src/main.cpp
    src/MainWindow.cpp
    src/debpackagehandler.cpp
)

set(QDEB_HEADERS
    src/MainWindow.h
    src/packagehandler.h
    src/debpackagehandler.h
)

qt_add_executable(qdeb
    ${QDEB_SOURCES}
    ${QDEB_HEADERS}
)

target_link_libraries(qdeb PRIVATE Qt6::Core Qt6::Widgets)

target_compile_options(qdeb PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS qdeb RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES qdeb.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES mime/qdeb.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)

foreach(size 16 32 48 64 128 256)
    install(
        FILES icons/hicolor/${size}x${size}/apps/qdeb.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
    )
endforeach()

install(
    FILES icons/hicolor/scalable/apps/qdeb.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)

# Optional non-root sanity checks for the pure parsing helpers.
option(QDEB_BUILD_TESTS "Build QDeb unit/sanity tests" OFF)
if(QDEB_BUILD_TESTS)
    enable_testing()
    add_executable(qdeb_tests
        tests/test_state_parsing.cpp
        src/debpackagehandler.cpp
    )
    target_link_libraries(qdeb_tests PRIVATE Qt6::Core)
    add_test(NAME qdeb_state_parsing COMMAND qdeb_tests)
endif()
