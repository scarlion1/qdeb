cmake_minimum_required(VERSION 3.16)

# Single source of truth for the version: the top entry of debian/changelog.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/debian/changelog" QDEB_CHANGELOG_HEAD LIMIT_COUNT 1)
if(NOT QDEB_CHANGELOG_HEAD MATCHES "^qdeb \\(([0-9]+(\\.[0-9]+)*)")
    message(FATAL_ERROR "Could not read version from debian/changelog: ${QDEB_CHANGELOG_HEAD}")
endif()
set(QDEB_VERSION "${CMAKE_MATCH_1}")

project(QDeb VERSION ${QDEB_VERSION} LANGUAGES CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS debian/changelog)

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

# Built-in copy of the icon, used as the window icon when the installed theme
# icon is missing (e.g. running ./build/qdeb without installing).
set(QDEB_ICON_SIZES 16 24 32 48 64 96 128 192 256)
set(QDEB_ICON_FILES)
foreach(size ${QDEB_ICON_SIZES})
    list(APPEND QDEB_ICON_FILES icons/hicolor/${size}x${size}/apps/qdeb.png)
endforeach()
qt_add_resources(qdeb "icons" PREFIX "/" FILES ${QDEB_ICON_FILES})

target_compile_options(qdeb PRIVATE -Wall -Wextra -Wpedantic)
target_compile_definitions(qdeb PRIVATE QDEB_VERSION="${PROJECT_VERSION}")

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
