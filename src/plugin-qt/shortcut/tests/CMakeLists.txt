# SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: LGPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(tst-brightnesspolicy
    tst_brightnesspolicy.cpp
)

target_include_directories(tst-brightnesspolicy PRIVATE
    ../tools/dde-shortcut-tool
    $<TARGET_PROPERTY:dde-shortcut-tool,BINARY_DIR>
)

target_link_libraries(tst-brightnesspolicy PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    Qt6::WaylandClient
)

add_dependencies(tst-brightnesspolicy dde-shortcut-tool)

add_test(NAME shortcut-brightnesspolicy COMMAND tst-brightnesspolicy)

add_executable(tst-physicalkeyalias
    tst_physicalkeyalias.cpp
    ../src/core/physicalkeyalias.cpp
)

target_include_directories(tst-physicalkeyalias PRIVATE
    ../src
)

target_link_libraries(tst-physicalkeyalias PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME shortcut-physicalkeyalias COMMAND tst-physicalkeyalias)

add_executable(tst-triggeractioncatalog
    tst_triggeractioncatalog.cpp
    ../src/core/triggeractioncatalog.cpp
)

target_include_directories(tst-triggeractioncatalog PRIVATE
    ../src
    ${CMAKE_CURRENT_BINARY_DIR}/..
)

add_dependencies(tst-triggeractioncatalog plugin-dde-shortcut)

target_link_libraries(tst-triggeractioncatalog PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME shortcut-triggeractioncatalog COMMAND tst-triggeractioncatalog)

add_executable(tst-gestureactioncatalog
    tst_gestureactioncatalog.cpp
    ../src/core/triggeractioncatalog.cpp
    ../src/core/gestureactioncatalog.cpp
)

target_include_directories(tst-gestureactioncatalog PRIVATE
    ../src
    ${CMAKE_CURRENT_BINARY_DIR}/..
)

add_dependencies(tst-gestureactioncatalog plugin-dde-shortcut)

target_link_libraries(tst-gestureactioncatalog PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME shortcut-gestureactioncatalog COMMAND tst-gestureactioncatalog)

pkg_check_modules(WAYLAND_SERVER REQUIRED IMPORTED_TARGET wayland-server)
find_program(WAYLAND_SCANNER_EXECUTABLE NAMES wayland-scanner REQUIRED)
set(SHORTCUT_PROTOCOL_XML ${TREELAND_PROTOCOLS_DATA_DIR}/treeland-shortcut-manager-unstable-v3.xml)
set(SHORTCUT_SERVER_HEADER ${CMAKE_CURRENT_BINARY_DIR}/wayland-treeland-shortcut-manager-v3-server-protocol.h)
set(SHORTCUT_TEST_PROTOCOL_CODE ${CMAKE_CURRENT_BINARY_DIR}/wayland-shortcut-test-protocol.c)
pkg_get_variable(WAYLAND_PROTOCOLS_DATA_DIR wayland-protocols pkgdatadir)
set(SHORTCUT_TEST_XDG_XML ${WAYLAND_PROTOCOLS_DATA_DIR}/stable/xdg-shell/xdg-shell.xml)
set(SHORTCUT_TEST_XDG_HEADER ${CMAKE_CURRENT_BINARY_DIR}/wayland-shortcut-test-xdg-shell-server-protocol.h)
set(SHORTCUT_TEST_XDG_CODE ${CMAKE_CURRENT_BINARY_DIR}/wayland-shortcut-test-xdg-shell-protocol.c)
add_custom_command(
    OUTPUT ${SHORTCUT_SERVER_HEADER} ${SHORTCUT_TEST_PROTOCOL_CODE}
    COMMAND ${WAYLAND_SCANNER_EXECUTABLE} server-header ${SHORTCUT_PROTOCOL_XML} ${SHORTCUT_SERVER_HEADER}
    COMMAND ${WAYLAND_SCANNER_EXECUTABLE} private-code ${SHORTCUT_PROTOCOL_XML} ${SHORTCUT_TEST_PROTOCOL_CODE}
    DEPENDS ${SHORTCUT_PROTOCOL_XML}
    VERBATIM
)
add_custom_command(
    OUTPUT ${SHORTCUT_TEST_XDG_HEADER} ${SHORTCUT_TEST_XDG_CODE}
    COMMAND ${WAYLAND_SCANNER_EXECUTABLE} server-header ${SHORTCUT_TEST_XDG_XML} ${SHORTCUT_TEST_XDG_HEADER}
    COMMAND ${WAYLAND_SCANNER_EXECUTABLE} private-code ${SHORTCUT_TEST_XDG_XML} ${SHORTCUT_TEST_XDG_CODE}
    DEPENDS ${SHORTCUT_TEST_XDG_XML}
    VERBATIM
)
add_executable(tst-waylandshortcuts
    tst_waylandshortcuts.cpp
    ${SHORTCUT_SERVER_HEADER}
    ${SHORTCUT_TEST_PROTOCOL_CODE}
    ${SHORTCUT_TEST_XDG_HEADER}
    ${SHORTCUT_TEST_XDG_CODE}
)
target_include_directories(tst-waylandshortcuts PRIVATE
    ../src
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}/..
)
target_link_libraries(tst-waylandshortcuts PRIVATE
    plugin-dde-shortcut
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    Qt6::DBus
    Qt6::WaylandClient
    Dtk6::Core
    PkgConfig::WAYLAND_SERVER
)
find_program(DBUS_RUN_SESSION_EXECUTABLE NAMES dbus-run-session REQUIRED)
add_test(NAME shortcut-waylandshortcuts
    COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:tst-waylandshortcuts>
)
set_tests_properties(shortcut-waylandshortcuts PROPERTIES TIMEOUT 30)

add_executable(tst-qkeysequenceconverter
    tst_qkeysequenceconverter.cpp
    ../src/core/qkeysequenceconverter.cpp
)

target_include_directories(tst-qkeysequenceconverter PRIVATE
    ../src
)

target_link_libraries(tst-qkeysequenceconverter PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Test
)

add_test(NAME shortcut-qkeysequenceconverter COMMAND tst-qkeysequenceconverter)

add_executable(tst-specialkeyhandler
    tst_specialkeyhandler.cpp
    ../shortcutlogging.cpp
    ../src/backend/specialkeyhandler.cpp
)

target_include_directories(tst-specialkeyhandler PRIVATE
    ..
    ../src
)

target_link_libraries(tst-specialkeyhandler PRIVATE
    Qt6::Core
    Qt6::DBus
    Qt6::Test
)

add_test(NAME shortcut-specialkeyhandler COMMAND tst-specialkeyhandler)

add_executable(tst-crosschannelactivationguard
    tst_crosschannelactivationguard.cpp
    ../src/core/crosschannelactivationguard.cpp
)

target_include_directories(tst-crosschannelactivationguard PRIVATE
    ../src
)

target_link_libraries(tst-crosschannelactivationguard PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME shortcut-crosschannelactivationguard COMMAND tst-crosschannelactivationguard)

add_executable(tst-modifierkeystate
    tst_modifierkeystate.cpp
    ../src/backend/x11/modifierkeystate.cpp
)

target_include_directories(tst-modifierkeystate PRIVATE
    ../src
)

target_link_libraries(tst-modifierkeystate PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME shortcut-modifierkeystate COMMAND tst-modifierkeystate)

add_executable(tst-x11shortcutpolicy
    tst_x11shortcutpolicy.cpp
    ../src/backend/x11/x11shortcutpolicy.cpp
)

target_include_directories(tst-x11shortcutpolicy PRIVATE
    ../src
)

target_link_libraries(tst-x11shortcutpolicy PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME shortcut-x11shortcutpolicy COMMAND tst-x11shortcutpolicy)

add_executable(tst-x11wmaccelconverter
    tst_x11wmaccelconverter.cpp
    ../src/backend/x11/x11wmaccelconverter.cpp
    ../src/core/qkeysequenceconverter.cpp
)

target_include_directories(tst-x11wmaccelconverter PRIVATE
    ../src
)

target_link_libraries(tst-x11wmaccelconverter PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Test
)

add_test(NAME shortcut-x11wmaccelconverter COMMAND tst-x11wmaccelconverter)

pkg_check_modules(XTST REQUIRED xtst)

add_executable(tst-x11recordmonitor
    tst_x11recordmonitor.cpp
    ../shortcutlogging.cpp
    ../src/backend/x11/modifierkeystate.cpp
    ../src/backend/x11/modifierkeymonitor.cpp
)

target_include_directories(tst-x11recordmonitor PRIVATE
    ..
    ../src
    ${XCB_INCLUDE_DIRS}
    ${XCB_XINPUT_INCLUDE_DIRS}
    ${X11_INCLUDE_DIRS}
    ${XCB_RECORD_INCLUDE_DIRS}
    ${XTST_INCLUDE_DIRS}
)

target_link_libraries(tst-x11recordmonitor PRIVATE
    Qt6::Core
    Qt6::Test
    ${XCB_LIBRARIES}
    ${XCB_XINPUT_LIBRARIES}
    ${X11_LIBRARIES}
    ${XCB_RECORD_LIBRARIES}
    ${XTST_LIBRARIES}
)

add_executable(tst-x11grabresilientshortcuts
    tst_x11grabresilientshortcuts.cpp
)

target_include_directories(tst-x11grabresilientshortcuts PRIVATE
    ../src
    ${X11_INCLUDE_DIRS}
    ${XTST_INCLUDE_DIRS}
)

target_link_libraries(tst-x11grabresilientshortcuts PRIVATE
    Qt6::Core
    Qt6::Test
    plugin-dde-shortcut
    ${X11_LIBRARIES}
    ${XTST_LIBRARIES}
)

# XTestFakeKeyEvent injects into the whole X server. Never run these tests on
# the developer's active display, where desktop shortcuts would also fire.
find_program(XVFB_RUN_EXECUTABLE NAMES xvfb-run)
if (XVFB_RUN_EXECUTABLE)
    add_test(
        NAME shortcut-x11recordmonitor
        COMMAND ${XVFB_RUN_EXECUTABLE} -a
                -s "-screen 0 1280x1024x24 +extension RECORD"
                $<TARGET_FILE:tst-x11recordmonitor>
    )
    add_test(
        NAME shortcut-x11grabresilientshortcuts
        COMMAND ${XVFB_RUN_EXECUTABLE} -a
                -s "-screen 0 1280x1024x24 +extension RECORD"
                $<TARGET_FILE:tst-x11grabresilientshortcuts>
    )
else()
    message(WARNING "xvfb-run was not found; unsafe X11 input-injection tests are disabled")
endif()
