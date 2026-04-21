cmake_minimum_required(VERSION 3.16)
project(QDeb VERSION 0.1.0 LANGUAGES CXX)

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

install(TARGETS qdeb RUNTIME DESTINATION bin)
