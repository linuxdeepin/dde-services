# SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: LGPL-3.0-or-later

# Shortcut Manager Plugin for deepin-service-manager
cmake_minimum_required(VERSION 3.16)

set(PLUGIN_NAME plugin-dde-shortcut)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Core DBus Gui WaylandClient Widgets)
# Qt >= 6.10 不再隐式加载 Private 配置, 使用 <Module>_PRIVATE_INCLUDE_DIRS 变量或链接
# Qt6::<Module>Private target 前需显式查找 (Qt 6.12 起 WaylandClient 并入 qtbase)
if (Qt6Gui_VERSION VERSION_GREATER_EQUAL "6.10.0")
    find_package(Qt6GuiPrivate REQUIRED NO_MODULE)
endif()
if (Qt6WaylandClient_VERSION VERSION_GREATER_EQUAL "6.10.0")
    find_package(Qt6WaylandClientPrivate REQUIRED NO_MODULE)
endif()
find_package(Dtk6 REQUIRED COMPONENTS Core DConfig Gui)
find_package(PkgConfig REQUIRED)
find_package(TreelandProtocols 0.7.0 REQUIRED)

pkg_check_modules(XCB REQUIRED xcb xcb-keysyms)
pkg_check_modules(XCB_XINPUT REQUIRED xcb-xinput)
pkg_check_modules(XCB_XTEST REQUIRED xcb-xtest)
pkg_check_modules(XCB_RECORD REQUIRED xcb-record)
pkg_check_modules(X11 REQUIRED x11)
pkg_check_modules(X11_XCB REQUIRED x11-xcb)
pkg_check_modules(WAYLAND_CLIENT REQUIRED wayland-client)
pkg_get_variable(WAYLAND_PROTOCOLS_DATA_DIR wayland-protocols pkgdatadir)
pkg_check_modules(XKBCOMMON REQUIRED xkbcommon)

# Set source file path (using sources from plugin directory)
set(SHORTCUT_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)

# Common sources shared between plugin and debug binary
set(SHORTCUT_COMMON_SOURCES
    shortcutlogging.cpp
    shortcutlogging.h
    ${SHORTCUT_SRC_DIR}/core/shortcutmanager.cpp
    ${SHORTCUT_SRC_DIR}/core/keybindingmanager.cpp
    ${SHORTCUT_SRC_DIR}/core/customshortcuttransaction.cpp
    ${SHORTCUT_SRC_DIR}/core/portalshortcuttypes.cpp
    ${SHORTCUT_SRC_DIR}/core/portalshortcutmanager.cpp
    ${SHORTCUT_SRC_DIR}/core/xdgshortcutparser.cpp
    ${SHORTCUT_SRC_DIR}/core/triggeractioncatalog.cpp
    ${SHORTCUT_SRC_DIR}/core/gestureactioncatalog.cpp
    ${SHORTCUT_SRC_DIR}/core/gesturemanager.cpp
    ${SHORTCUT_SRC_DIR}/core/crosschannelactivationguard.cpp
    ${SHORTCUT_SRC_DIR}/core/crosschannelactivationguard.h
    ${SHORTCUT_SRC_DIR}/core/sessionactivemonitor.cpp
    ${SHORTCUT_SRC_DIR}/core/sessionactivemonitor.h
    ${SHORTCUT_SRC_DIR}/core/sessiongestureguard.cpp
    ${SHORTCUT_SRC_DIR}/core/qkeysequenceconverter.cpp
    ${SHORTCUT_SRC_DIR}/core/physicalkeyalias.cpp
    ${SHORTCUT_SRC_DIR}/core/commandlineparser.cpp
    ${SHORTCUT_SRC_DIR}/core/actionexecutor.cpp
    ${SHORTCUT_SRC_DIR}/core/serviceactionexecutor.cpp
    ${SHORTCUT_SRC_DIR}/core/translationmanager.cpp
    ${SHORTCUT_SRC_DIR}/config/configloader.cpp
    ${SHORTCUT_SRC_DIR}/config/customshortcutstore.cpp
    ${SHORTCUT_SRC_DIR}/config/portalshortcutstore.cpp
    ${SHORTCUT_SRC_DIR}/backend/abstractkeyhandler.h
    ${SHORTCUT_SRC_DIR}/backend/abstractgesturehandler.h
    ${SHORTCUT_SRC_DIR}/backend/specialkeyhandler.cpp
    ${SHORTCUT_SRC_DIR}/backend/x11/x11keyhandler.cpp
    ${SHORTCUT_SRC_DIR}/backend/x11/x11helper.cpp
    ${SHORTCUT_SRC_DIR}/backend/x11/modifierkeystate.cpp
    ${SHORTCUT_SRC_DIR}/backend/x11/modifierkeymonitor.cpp
    ${SHORTCUT_SRC_DIR}/backend/x11/x11numlockstatecontroller.cpp
    ${SHORTCUT_SRC_DIR}/backend/x11/x11numlockstatecontroller.h
    ${SHORTCUT_SRC_DIR}/backend/x11/x11shortcutpolicy.cpp
    ${SHORTCUT_SRC_DIR}/backend/x11/x11wmaccelconverter.cpp
    ${SHORTCUT_SRC_DIR}/backend/x11/systemgestureproxy.cpp
    ${SHORTCUT_SRC_DIR}/backend/x11/x11gestureactionexecutor.cpp
    ${SHORTCUT_SRC_DIR}/backend/x11/x11gesturehandler.cpp
    ${SHORTCUT_SRC_DIR}/backend/wayland/treelandshortcutwrapper.cpp
    ${SHORTCUT_SRC_DIR}/backend/wayland/waylandkeyhandler.cpp
    ${SHORTCUT_SRC_DIR}/backend/wayland/waylandgesturehandler.cpp
)

# Plugin sources (plugin-specific + common)
set(PLUGIN_SOURCES
    plugin.cpp
    pluginshortcutmanager.cpp
    pluginshortcutmanager.h
    ${SHORTCUT_COMMON_SOURCES}
)

# Create plugin library
qt_add_library(${PLUGIN_NAME} SHARED ${PLUGIN_SOURCES})

# Wayland Protocol Generation
qt6_generate_wayland_protocol_client_sources(
    ${PLUGIN_NAME}
    FILES
        ${TREELAND_PROTOCOLS_DATA_DIR}/treeland-shortcut-manager-unstable-v3.xml
)

# Add generated protocol files
target_sources(${PLUGIN_NAME} PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/wayland-treeland-shortcut-manager-unstable-v3-protocol.c
)

target_link_libraries(${PLUGIN_NAME} PRIVATE
    Qt6::Core
    Qt6::DBus
    Qt6::Gui
    Qt6::WaylandClient
    Dtk6::Core
    Dtk6::Gui
    ${XCB_LIBRARIES}
    ${XCB_XINPUT_LIBRARIES}
    ${XCB_XTEST_LIBRARIES}
    ${XCB_RECORD_LIBRARIES}
    ${X11_LIBRARIES}
    ${X11_XCB_LIBRARIES}
    ${WAYLAND_CLIENT_LIBRARIES}
    ${XKBCOMMON_LIBRARIES}
)

target_include_directories(${PLUGIN_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${SHORTCUT_SRC_DIR}
    ${XCB_INCLUDE_DIRS}
    ${XCB_XINPUT_INCLUDE_DIRS}
    ${XCB_XTEST_INCLUDE_DIRS}
    ${XCB_RECORD_INCLUDE_DIRS}
    ${X11_INCLUDE_DIRS}
    ${X11_XCB_INCLUDE_DIRS}
    ${WAYLAND_CLIENT_INCLUDE_DIRS}
    ${XKBCOMMON_INCLUDE_DIRS}
)

# Install plugin
install(TARGETS ${PLUGIN_NAME}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/deepin-service-manager)

# Install configuration files
install(FILES plugin-dde-shortcut.json
        DESTINATION share/deepin-service-manager/user)

# Install DConfig configuration files
# Shortcut configs use org.deepin.shortcut.json; gesture configs use org.deepin.gesture.json
file(GLOB SHORTCUT_CONFIG_SUBDIRS
    "${CMAKE_CURRENT_SOURCE_DIR}/configs/org.deepin.dde.keybinding.shortcut.*"
)
file(GLOB GESTURE_CONFIG_SUBDIRS
    "${CMAKE_CURRENT_SOURCE_DIR}/configs/org.deepin.dde.keybinding.gesture.*"
)

# Install JSON config file for each subdirectory
# Note: BASE must be the absolute path to the configs directory so that
# dtk_add_config_meta_files can correctly calculate the relative path of subdirectories
foreach(SUBDIR_PATH ${SHORTCUT_CONFIG_SUBDIRS})
    dtk_add_config_meta_files(
        APPID "org.deepin.dde.keybinding"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/configs"
        FILES "${SUBDIR_PATH}/org.deepin.shortcut.json"
    )
endforeach()

# install base json config
dtk_add_config_meta_files(
    APPID "org.deepin.dde.keybinding"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/configs/org.deepin.shortcut.json"
)

# X11 NumLock state persistence owned by the shortcut service.
dtk_add_config_meta_files(
    APPID "org.deepin.dde.keybinding"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/configs/org.deepin.dde.keybinding.keyboard.json"
)

dtk_add_config_meta_files(
    APPID "org.deepin.dde.keybinding"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/configs/org.deepin.shortcut.portal.json"
)

foreach(SUBDIR_PATH ${GESTURE_CONFIG_SUBDIRS})
    dtk_add_config_meta_files(
        APPID "org.deepin.dde.keybinding"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/configs"
        FILES "${SUBDIR_PATH}/org.deepin.gesture.json"
    )
endforeach()

install(FILES configs/org.deepin.dde.keybinding.ini 
        DESTINATION share/deepin/org.deepin.dde.keybinding)

install(PROGRAMS
        scripts/toggle-grand-search
        DESTINATION libexec/dde-services/keybinding)

# GlobalShortcuts portal provider. It is a separate UI process and must not
# run inside deepin-service-manager.
set(PORTAL_PROVIDER_TARGET dde-global-shortcuts-provider)
set(PORTAL_PROVIDER_SOURCES
    provider/main.cpp
    provider/globalshortcutsprovider.cpp
    provider/globalshortcutsprovider.h
    provider/globalshortcutsdialog.cpp
    provider/globalshortcutsdialog.h
    provider/shortcutcapturecontroller.cpp
    provider/shortcutcapturecontroller.h
    provider/x11shortcutcapture.cpp
    provider/x11shortcutcapture.h
    provider/treelandshortcutcapture.cpp
    provider/treelandshortcutcapture.h
    provider/waylandforeignparent.cpp
    provider/waylandforeignparent.h
    ${SHORTCUT_SRC_DIR}/core/portalshortcuttypes.cpp
    ${SHORTCUT_SRC_DIR}/core/qkeysequenceconverter.cpp
)

qt_add_executable(${PORTAL_PROVIDER_TARGET} ${PORTAL_PROVIDER_SOURCES})

qt6_generate_wayland_protocol_client_sources(
    ${PORTAL_PROVIDER_TARGET}
    FILES
        ${WAYLAND_PROTOCOLS_DATA_DIR}/unstable/xdg-foreign/xdg-foreign-unstable-v2.xml
)

# Reuse the Treeland client code generated for the plugin. Generating the same
# protocol twice in one CMake binary directory creates duplicate custom rules.
target_sources(${PORTAL_PROVIDER_TARGET} PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/qwayland-treeland-shortcut-manager-unstable-v3.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/wayland-treeland-shortcut-manager-unstable-v3-protocol.c
)
add_dependencies(${PORTAL_PROVIDER_TARGET} ${PLUGIN_NAME})

target_include_directories(${PORTAL_PROVIDER_TARGET} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${SHORTCUT_SRC_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}
    ${XCB_INCLUDE_DIRS}
    ${X11_INCLUDE_DIRS}
    ${WAYLAND_CLIENT_INCLUDE_DIRS}
    ${Qt6Gui_PRIVATE_INCLUDE_DIRS}
    ${Qt6WaylandClient_PRIVATE_INCLUDE_DIRS}
)

target_link_libraries(${PORTAL_PROVIDER_TARGET} PRIVATE
    Qt6::Core
    Qt6::DBus
    Qt6::Gui
    Qt6::Widgets
    Qt6::WaylandClient
    Qt6::WaylandClientPrivate
    ${XCB_LIBRARIES}
    ${X11_LIBRARIES}
    ${X11_XCB_LIBRARIES}
    ${WAYLAND_CLIENT_LIBRARIES}
)

install(TARGETS ${PORTAL_PROVIDER_TARGET}
        RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})

configure_file(
    provider/org.deepin.dde.GlobalShortcutsProvider1.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/org.deepin.dde.GlobalShortcutsProvider1.service
    @ONLY
)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.deepin.dde.GlobalShortcutsProvider1.service
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/dbus-1/services)

# The provider must be launched by the systemd user manager (via
# SystemdService above) instead of being forked directly by dbus-daemon:
# the session bus activation environment may lack DISPLAY/WAYLAND_DISPLAY,
# which would leave the provider unable to open any dialog window.
configure_file(
    provider/dde-global-shortcuts-provider.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/dde-global-shortcuts-provider.service
    @ONLY
)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/dde-global-shortcuts-provider.service
        DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user/)

# ============ i18n Translation Support ============
# Install i18n extraction tool
install(PROGRAMS tools/extract_shortcuts_i18n.py 
        DESTINATION bin 
        RENAME extract_shortcuts_i18n)

# Install CMake helper module
install(FILES cmake/DdeShortcutI18n.cmake 
        DESTINATION lib/${CMAKE_LIBRARY_ARCHITECTURE}/cmake/DdeShortcutI18n
        RENAME DdeShortcutI18nConfig.cmake)

# i18n integration
find_package(Qt6 REQUIRED COMPONENTS LinguistTools)

set(I18N_LANGUAGES
    "zh_CN" "zh_HK" "zh_TW" "en" "ast" "az" "bg" "bo" "ca" "cs" "da"
    "de" "el" "es" "et" "eu" "fa" "fi" "fr" "gl" "he" "hi" "hr" "hu"
    "hy" "id" "it" "ja" "ka" "kk" "ko" "ky" "lt" "lv" "ms" "nb" "ne"
    "nl" "pa" "pl" "pt_BR" "pt" "ro" "ru" "sk" "sl" "sq" "sr" "sv" "th"
    "tr" "ug" "uk" "vi"
)

set(PORTAL_PROVIDER_TS_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/provider/translations/${PORTAL_PROVIDER_TARGET}.ts"
)
if(NOT EXISTS "${PORTAL_PROVIDER_TS_FILES}")
    message(FATAL_ERROR "Missing provider translation template: ${PORTAL_PROVIDER_TS_FILES}")
endif()
foreach(LANG ${I18N_LANGUAGES})
    set(TS_FILE "${CMAKE_CURRENT_SOURCE_DIR}/provider/translations/${PORTAL_PROVIDER_TARGET}_${LANG}.ts")
    if(NOT EXISTS "${TS_FILE}")
        message(FATAL_ERROR "Missing provider translation template: ${TS_FILE}")
    endif()
    list(APPEND PORTAL_PROVIDER_TS_FILES "${TS_FILE}")
endforeach()

set(PORTAL_PROVIDER_I18N_SOURCES
    provider/globalshortcutsprovider.cpp
    provider/globalshortcutsdialog.cpp
    provider/shortcutcapturecontroller.cpp
    provider/x11shortcutcapture.cpp
)
qt_add_translations(${PORTAL_PROVIDER_TARGET}
    SOURCE_TARGETS ${PORTAL_PROVIDER_TARGET}
    LUPDATE_TARGET ${PORTAL_PROVIDER_TARGET}_lupdate
    LRELEASE_TARGET ${PORTAL_PROVIDER_TARGET}_lrelease
    TS_FILES ${PORTAL_PROVIDER_TS_FILES}
    SOURCES ${PORTAL_PROVIDER_I18N_SOURCES}
    LUPDATE_OPTIONS "-locations" "none"
    LRELEASE_OPTIONS "-silent"
    QM_FILES_OUTPUT_VARIABLE PORTAL_PROVIDER_QM_FILES
)
install(FILES ${PORTAL_PROVIDER_QM_FILES}
        DESTINATION ${CMAKE_INSTALL_DATADIR}/${PORTAL_PROVIDER_TARGET}/translations)

include(cmake/DdeShortcutI18n.cmake)

dde_shortcut_add_translations(
    APP_ID "org.deepin.dde.keybinding"
    CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/configs"
    EXTRA_SOURCES "${SHORTCUT_SRC_DIR}/core/gestureactioncatalog.cpp"
    LANGUAGES ${I18N_LANGUAGES}
)

# subdirectory
add_subdirectory(tools)
add_subdirectory(dde-app-shortcuts)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# ============ Debug Standalone Binary (Optional) ============
option(BUILD_SHORTCUT_DEBUG_BINARY "Build standalone debug binary for dde-shortcut" ON)

if(BUILD_SHORTCUT_DEBUG_BINARY)
    message(STATUS "Building standalone debug binary: dde-shortcut-debug")
    
    # Create standalone executable (reuse common sources)
    add_executable(dde-shortcut-debug
        ${SHORTCUT_SRC_DIR}/main.cpp
        ${SHORTCUT_COMMON_SOURCES}
        # Reuse Wayland protocol files generated for plugin
        ${CMAKE_CURRENT_BINARY_DIR}/wayland-treeland-shortcut-manager-unstable-v3-protocol.c
        ${CMAKE_CURRENT_BINARY_DIR}/qwayland-treeland-shortcut-manager-unstable-v3.cpp
    )
    
    # Enable AUTOMOC for debug binary
    set_target_properties(dde-shortcut-debug PROPERTIES AUTOMOC ON)
    
    # Add dependency on plugin to ensure protocol files are generated first
    add_dependencies(dde-shortcut-debug ${PLUGIN_NAME})
    
    target_link_libraries(dde-shortcut-debug PRIVATE
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        Qt6::WaylandClient
        Dtk6::Core
        Dtk6::Gui
        ${XCB_LIBRARIES}
        ${XCB_XINPUT_LIBRARIES}
        ${XCB_XTEST_LIBRARIES}
        ${XCB_RECORD_LIBRARIES}
        ${X11_LIBRARIES}
        ${X11_XCB_LIBRARIES}
        ${WAYLAND_CLIENT_LIBRARIES}
        ${XKBCOMMON_LIBRARIES}
    )
    
    target_include_directories(dde-shortcut-debug PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${SHORTCUT_SRC_DIR}
        ${CMAKE_CURRENT_BINARY_DIR}  # For generated Wayland headers
        ${XCB_INCLUDE_DIRS}
        ${XCB_XINPUT_INCLUDE_DIRS}
        ${XCB_XTEST_INCLUDE_DIRS}
        ${XCB_RECORD_INCLUDE_DIRS}
        ${X11_INCLUDE_DIRS}
        ${X11_XCB_INCLUDE_DIRS}
        ${WAYLAND_CLIENT_INCLUDE_DIRS}
        ${XKBCOMMON_INCLUDE_DIRS}
    )
endif()
