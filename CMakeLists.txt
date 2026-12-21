cmake_minimum_required(VERSION 3.21)
project(epubedit LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Concurrent Qml Quick QuickControls2 DBus Test)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBZIP REQUIRED IMPORTED_TARGET libzip)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB epubedit_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM epubedit_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(epubedit_core STATIC ${epubedit_sources})
target_include_directories(epubedit_core PUBLIC src)
target_link_libraries(epubedit_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Concurrent Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus
  PkgConfig::LIBZIP)
target_compile_options(epubedit_core PUBLIC -Wall -Wextra)

add_executable(epubedit src/main.cpp src/resources.qrc)
target_link_libraries(epubedit PRIVATE epubedit_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(epubedit_tests tests/epubedit_tests.cpp src/resources.qrc)
target_link_libraries(epubedit_tests PRIVATE epubedit_core Qt6::Test)
add_test(NAME epubedit_tests COMMAND epubedit_tests)
set_tests_properties(epubedit_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS epubedit RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/epubedit.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/epubedit.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/epubedit)
