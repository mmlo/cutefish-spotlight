# SPDX-License-Identifier: BSD-3-Clause

cmake_minimum_required(VERSION 3.16)

project(cutefish-spotlight VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)
include(CTest)

find_package(CutefishToolkit REQUIRED)

add_library(spotlight-index STATIC src/index.cpp)
target_include_directories(spotlight-index PUBLIC src)
target_link_libraries(spotlight-index PUBLIC Cutefish::ToolkitBase)

add_executable(cutefish-spotlight
    src/main.cpp
    src/panel.cpp
    src/shortcut.cpp
)
target_include_directories(cutefish-spotlight PRIVATE src)
target_link_libraries(cutefish-spotlight PRIVATE spotlight-index Cutefish::Toolkit)

add_executable(spotlight-index-check tests/check_index.cpp)
target_link_libraries(spotlight-index-check PRIVATE spotlight-index)
if(BUILD_TESTING)
    add_test(NAME spotlight-index-check COMMAND spotlight-index-check)
endif()

install(TARGETS cutefish-spotlight RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

cutefish_add_translations(cutefish-spotlight
    SOURCES src
    DESKTOP_FILES data/cutefish-spotlight.desktop data/cutefish-spotlight-autostart.desktop)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cutefish-spotlight.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# Absolute on purpose. With -DCMAKE_INSTALL_PREFIX=/usr, a relative SYSCONFDIR
# is installed under /usr/etc on some CMake versions, and that is not autostart.
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cutefish-spotlight-autostart.desktop
    DESTINATION /etc/xdg/autostart)
install(FILES data/cutefish-spotlight.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/cutefish-spotlight)
