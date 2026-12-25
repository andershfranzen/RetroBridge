cmake_minimum_required(VERSION 3.21)
project(retrobridge LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB retrobridge_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM retrobridge_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(retrobridge_core STATIC ${retrobridge_sources})
target_include_directories(retrobridge_core PUBLIC src)
target_link_libraries(retrobridge_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(retrobridge_core PUBLIC -Wall -Wextra)

add_executable(retrobridge src/main.cpp src/resources.qrc)
target_link_libraries(retrobridge PRIVATE retrobridge_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(retrobridge_tests tests/retrobridge_tests.cpp src/resources.qrc)
target_link_libraries(retrobridge_tests PRIVATE retrobridge_core Qt6::Test)
add_test(NAME retrobridge_tests COMMAND retrobridge_tests)
set_tests_properties(retrobridge_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
set_target_properties(retrobridge PROPERTIES OUTPUT_NAME retrobridge-community)
install(TARGETS retrobridge RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/retrobridge.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications RENAME retrobridge-community.desktop)
install(FILES share/retrobridge.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME retrobridge-community.svg)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/retrobridge-community)

install(FILES link/protocol.py link/developer.py link/system_report.py link/agent.py link/pairing.py link/tray.py link/view.py link/workspace.py
        ${CMAKE_BINARY_DIR}/RetroBridge.exe ${CMAKE_BINARY_DIR}/SystemTools.exe DESTINATION lib/retrobridge-community)
install(PROGRAMS link/private link/desktop DESTINATION lib/retrobridge-community)
install(FILES share/retrobridge.service DESTINATION share/systemd/user RENAME retrobridge-community.service)
install(FILES share/retrobridge-display.service DESTINATION share/systemd/user RENAME retrobridge-community-display.service)
install(PROGRAMS link/retrobridge-mcp DESTINATION bin)
install(PROGRAMS link/releases.py DESTINATION bin RENAME retrobridge-update)
install(PROGRAMS bin/retrobridge-rollback DESTINATION bin)
