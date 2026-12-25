cmake_minimum_required(VERSION 3.21)
project(teleprompter LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Multimedia Network Qml OpenGL Quick QuickControls2 DBus Test)
find_package(PkgConfig REQUIRED)
pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)
pkg_check_modules(UDEV REQUIRED IMPORTED_TARGET libudev)
pkg_check_modules(ONNX REQUIRED IMPORTED_TARGET libonnxruntime)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB teleprompter_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM teleprompter_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(teleprompter_core STATIC ${teleprompter_sources})
target_include_directories(teleprompter_core PUBLIC src)
target_link_libraries(teleprompter_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Multimedia Qt6::Network Qt6::Qml Qt6::OpenGL Qt6::Quick Qt6::QuickControls2 Qt6::DBus
  PkgConfig::DRM PkgConfig::UDEV PkgConfig::ONNX)
target_compile_options(teleprompter_core PUBLIC -Wall -Wextra)

add_executable(teleprompter src/main.cpp src/resources.qrc)
target_link_libraries(teleprompter PRIVATE teleprompter_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(teleprompter_tests tests/teleprompter_tests.cpp src/resources.qrc)
target_link_libraries(teleprompter_tests PRIVATE teleprompter_core Qt6::Test)
add_test(NAME teleprompter_tests COMMAND teleprompter_tests)
set_tests_properties(teleprompter_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS teleprompter RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/teleprompter.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/teleprompter.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
# Not in place, as it names the user it is for; the README says how to use it.
install(FILES share/72-teleprompter.rules DESTINATION ${CMAKE_INSTALL_DATADIR}/teleprompter)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/teleprompter)
