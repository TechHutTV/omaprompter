cmake_minimum_required(VERSION 3.21)
project(omaprompter LANGUAGES CXX)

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
file(GLOB omaprompter_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM omaprompter_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(omaprompter_core STATIC ${omaprompter_sources})
target_include_directories(omaprompter_core PUBLIC src)
target_link_libraries(omaprompter_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Multimedia Qt6::Network Qt6::Qml Qt6::OpenGL Qt6::Quick Qt6::QuickControls2 Qt6::DBus
  PkgConfig::DRM PkgConfig::UDEV PkgConfig::ONNX)
target_compile_options(omaprompter_core PUBLIC -Wall -Wextra)

add_executable(omaprompter src/main.cpp src/resources.qrc)
target_link_libraries(omaprompter PRIVATE omaprompter_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(omaprompter_tests tests/omaprompter_tests.cpp src/resources.qrc)
target_link_libraries(omaprompter_tests PRIVATE omaprompter_core Qt6::Test)
add_test(NAME omaprompter_tests COMMAND omaprompter_tests)
set_tests_properties(omaprompter_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS omaprompter RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/omaprompter.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/omaprompter.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
# Not in place, as it names the user it is for; the README says how to use it.
install(FILES share/72-omaprompter.rules DESTINATION ${CMAKE_INSTALL_DATADIR}/omaprompter)
# The bar plugin; each user links it in, as the README says.
install(DIRECTORY plugin/ DESTINATION ${CMAKE_INSTALL_DATADIR}/omaprompter/plugin)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omaprompter)
