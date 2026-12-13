# SPDX-License-Identifier: BSD-3-Clause

cmake_minimum_required(VERSION 3.16)

project(cutefish-spotlight VERSION 1.3.0 LANGUAGES CXX)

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
target_compile_definitions(cutefish-spotlight PRIVATE
    "SPOTLIGHT_SITE_DIR=\"${CMAKE_INSTALL_FULL_DATADIR}/cutefish-spotlight/sites\""
    "SPOTLIGHT_SOURCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}\"")

add_executable(spotlight-index-check tests/check_index.cpp)
target_link_libraries(spotlight-index-check PRIVATE spotlight-index)
if(BUILD_TESTING)
    add_test(NAME spotlight-index-check COMMAND spotlight-index-check)
endif()

install(TARGETS cutefish-spotlight RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY data/sites/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/cutefish-spotlight/sites
    FILES_MATCHING PATTERN "*.png")

cutefish_add_translations(cutefish-spotlight
    SOURCES src
    DESKTOP_FILES data/cutefish-spotlight.desktop data/cutefish-spotlight-autostart.desktop)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cutefish-spotlight.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# Absolute on purpose. With -DCMAKE_INSTALL_PREFIX=/usr, a relative SYSCONFDIR
# is installed under /usr/etc on some CMake versions, and that is not autostart.
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/cutefish-spotlight-autostart.desktop
    DESTINATION /etc/xdg/autostart)
foreach(icon_size 16 22 24 32 48 64 128 256 512)
    install(FILES data/icons/hicolor/${icon_size}x${icon_size}/apps/cutefish-spotlight.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${icon_size}x${icon_size}/apps)
endforeach()
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/cutefish-spotlight)
