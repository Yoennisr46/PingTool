cmake_minimum_required(VERSION 3.16)

project(PingTool VERSION 0.1 LANGUAGES CXX)

# ===============================================================
# Configuración general
# ===============================================================
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(BUILD_SERVICE "Compilar el daemon de vigilancia pingtool_service" ON)

# ===============================================================
# CRT estático (solo MSVC)
# ===============================================================
if(MSVC)
    option(STATIC_CRT
        "Enlazar el CRT estáticamente (/MT) para no requerir VC++ Redistributable"
        OFF)
    if(STATIC_CRT)
        set(CMAKE_MSVC_RUNTIME_LIBRARY
            "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        message(STATUS "CRT estático habilitado (/MT) — sin VC++ Redistributable")
    else()
        set(CMAKE_MSVC_RUNTIME_LIBRARY
            "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
        message(STATUS "CRT dinámico (/MD) — windeployqt --compiler-runtime copiará vcruntime140*.dll")
    endif()
endif()

# ===============================================================
# Paquetes de Qt
# ===============================================================
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS
    Widgets Core Gui Sql Network Multimedia Concurrent Svg
)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS
    Widgets Core Gui Sql Network Multimedia Concurrent Svg
)

find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS MultimediaWidgets)

if(QT_VERSION_MAJOR EQUAL 5)
    message(STATUS "Compilando contra Qt 5.15 LTS — soporte Windows 7/8/8.1")
elseif(QT_VERSION_MAJOR EQUAL 6)
    message(STATUS "Compilando contra Qt 6 — soporte Windows 10+ / Linux / macOS")
endif()

if(NOT TARGET Qt${QT_VERSION_MAJOR}::Svg)
    message(FATAL_ERROR
        "Qt Svg no encontrado.\n"
        "  Debian/Ubuntu: sudo apt install libqt6svg6-dev\n"
        "  Fedora:        sudo dnf install qt6-qtsvg-devel\n"
        "  Windows/macOS: instala el módulo 'Qt Svg' con el Qt Maintenance Tool.")
endif()

# ===============================================================
# Librería estática COMÚN (compartida por GUI y daemon)
# ===============================================================
add_library(pingtool_common STATIC
    # --- Helpers de BD ---
    databasehelper.cpp
    databasehelper.h
    dbconfig.cpp
    dbconfig.h

    # --- Monitoreo ---
    pingthread.cpp
    pingthread.h
    threadpoolhelper.cpp
    threadpoolhelper.h

    # --- Elección de líder ---
    leaderelection.cpp
    leaderelection.h

    # --- Control del servicio (--install / --status / etc.) ---
    servicecontrol.cpp
    servicecontrol.h

    # --- Gestor de respaldos ---
    backupmanager.cpp
    backupmanager.h

    # --- Watchdog de conexión a BD ---
    connectionmonitor.cpp
    connectionmonitor.h

    # --- Constantes compartidas ---
    equiposcolumns.h
)

target_include_directories(pingtool_common PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(pingtool_common PUBLIC
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Sql
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Concurrent
)

# ===============================================================
# Ejecutable principal (GUI) — PingTool
# ===============================================================
set(GUI_SOURCES
    main.cpp
    loginwindow.cpp
    mainwindow.cpp
    settingswindow.cpp
    networkmapwindow.cpp
    aboutdialog.cpp
    helpwindow.cpp
    thememanager.cpp
    iconprovider.cpp
    taskbarprogresshelper.cpp
    leddisplaylabel.cpp
    waitingconnectiondialog.cpp
)

set(GUI_HEADERS
    loginwindow.h
    mainwindow.h
    settingswindow.h
    networkmapwindow.h
    aboutdialog.h
    helpwindow.h
    thememanager.h
    iconprovider.h
    taskbarprogresshelper.h
    estadodelegate.h
    checkablesqlmodel.h
    centeredmessagebox.h
    leddisplaylabel.h
    waitingconnectiondialog.h
)

set(GUI_FORMS
    mainwindow.ui
)

set(GUI_RESOURCES
    sources.qrc
    appicon.rc
)

add_executable(PingTool
    ${GUI_SOURCES}
    ${GUI_HEADERS}
    ${GUI_FORMS}
    ${GUI_RESOURCES}
)

target_link_libraries(PingTool PRIVATE
    pingtool_common
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Multimedia
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Sql
    Qt${QT_VERSION_MAJOR}::Svg
)

if(TARGET Qt${QT_VERSION_MAJOR}::MultimediaWidgets)
    target_link_libraries(PingTool PRIVATE Qt${QT_VERSION_MAJOR}::MultimediaWidgets)
endif()

if(WIN32)
    target_link_libraries(PingTool PRIVATE dwmapi shell32 ole32 advapi32)
endif()

set_target_properties(PingTool PROPERTIES
    ${BUNDLE_ID_OPTION}
    WIN32_EXECUTABLE TRUE
)

include(GNUInstallDirs)
install(TARGETS PingTool
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(PingTool)
endif()

# ===============================================================
# Ejecutable del daemon (headless) — pingtool_service
# ===============================================================
if(BUILD_SERVICE)
    set(SERVICE_SOURCES
        servicemain.cpp
        monitoringservice.cpp
    )

    set(SERVICE_HEADERS
        monitoringservice.h
    )

    add_executable(pingtool_service
        ${SERVICE_SOURCES}
        ${SERVICE_HEADERS}
    )

    target_link_libraries(pingtool_service PRIVATE
        pingtool_common
    )

    if(WIN32)
        target_link_libraries(pingtool_service PRIVATE advapi32)
    endif()

    install(TARGETS pingtool_service
        BUNDLE DESTINATION .
        LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )

    if(QT_VERSION_MAJOR EQUAL 6)
        qt_finalize_executable(pingtool_service)
    endif()
endif()

# ===============================================================
# Auto-deploy Qt en Windows (DLLs + CRT)
# ===============================================================
if(WIN32)
    get_target_property(QMAKE_EXE Qt${QT_VERSION_MAJOR}::qmake IMPORTED_LOCATION)
    if(NOT QMAKE_EXE)
        get_target_property(QT_QMAKE_EXECUTABLE Qt${QT_VERSION_MAJOR}::qmake LOCATION)
        set(QMAKE_EXE "${QT_QMAKE_EXECUTABLE}")
    endif()
    get_filename_component(QT_BIN_DIR "${QMAKE_EXE}" DIRECTORY)

    find_program(WINDEPLOYQT_EXE windeployqt HINTS "${QT_BIN_DIR}")
    if(WINDEPLOYQT_EXE)
        message(STATUS "windeployqt encontrado en: ${WINDEPLOYQT_EXE}")

        add_custom_command(TARGET PingTool POST_BUILD
            COMMAND "${WINDEPLOYQT_EXE}"
                    --compiler-runtime
                    --no-translations
                    --no-system-d3d-compiler
                    --no-opengl-sw
                    "$<TARGET_FILE:PingTool>"
            COMMENT "windeployqt (Qt DLLs + VC++ runtime) → $<TARGET_FILE_DIR:PingTool>"
            VERBATIM
        )

        if(TARGET pingtool_service)
            add_custom_command(TARGET pingtool_service POST_BUILD
                COMMAND "${WINDEPLOYQT_EXE}"
                        --compiler-runtime
                        --no-translations
                        --no-system-d3d-compiler
                        --no-opengl-sw
                        "$<TARGET_FILE:pingtool_service>"
                COMMENT "windeployqt (Qt DLLs + VC++ runtime) → $<TARGET_FILE_DIR:pingtool_service>"
                VERBATIM
            )
        endif()
    else()
        message(WARNING
            "windeployqt no encontrado en el PATH ni en ${QT_BIN_DIR}.\n"
            "Ejecútalo manualmente antes de empaquetar:\n"
            "    ${QT_BIN_DIR}/windeployqt.exe --compiler-runtime <ruta-al-exe>")
    endif()
endif()

# ===============================================================
# Target `dist` — carpeta lista para empaquetar
# ===============================================================
if(WIN32)
    add_custom_target(dist
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${CMAKE_BINARY_DIR}/dist"
        COMMAND ${CMAKE_COMMAND} -E make_directory  "${CMAKE_BINARY_DIR}/dist/bin"
        COMMAND ${CMAKE_COMMAND} -E copy
                "$<TARGET_FILE:PingTool>" "${CMAKE_BINARY_DIR}/dist/bin/"
        COMMENT "Copiando PingTool.exe a dist/bin/"
        VERBATIM
    )

    if(TARGET pingtool_service)
        add_custom_command(TARGET dist POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy
                    "$<TARGET_FILE:pingtool_service>" "${CMAKE_BINARY_DIR}/dist/bin/"
            COMMENT "Copiando pingtool_service.exe a dist/bin/"
            VERBATIM
        )
    endif()

    add_custom_command(TARGET dist POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "$<TARGET_FILE_DIR:PingTool>" "${CMAKE_BINARY_DIR}/dist/bin"
        COMMENT "Copiando DLLs de Qt a dist/bin/"
        VERBATIM
    )

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/packaging)
        add_custom_command(TARGET dist POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${CMAKE_CURRENT_SOURCE_DIR}/packaging"
                    "${CMAKE_BINARY_DIR}/dist/packaging"
            COMMENT "Copiando packaging/ a dist/packaging/"
            VERBATIM
        )
    endif()
else()
    add_custom_target(dist
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${CMAKE_BINARY_DIR}/dist"
        COMMAND ${CMAKE_COMMAND} --install "${CMAKE_BINARY_DIR}" --prefix "${CMAKE_BINARY_DIR}/dist"
        COMMENT "Empaquetando binarios en ${CMAKE_BINARY_DIR}/dist"
        VERBATIM
    )

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/packaging)
        add_custom_command(TARGET dist POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${CMAKE_CURRENT_SOURCE_DIR}/packaging"
                    "${CMAKE_BINARY_DIR}/dist/packaging"
            COMMENT "Copiando packaging/ a dist/packaging/"
            VERBATIM
        )
    endif()
endif()

if(BUILD_SERVICE)
    add_dependencies(dist pingtool_service)
endif()
add_dependencies(dist PingTool)

# ===============================================================
# Instalación estándar (make install) — recursos de escritorio
# ===============================================================
if(UNIX AND NOT APPLE)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/icons/network.svg)
        install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/icons/network.svg
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
            RENAME PingTool.svg
        )
    endif()

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/packaging/PingTool.desktop.in)
        configure_file(
            ${CMAKE_CURRENT_SOURCE_DIR}/packaging/PingTool.desktop.in
            ${CMAKE_CURRENT_BINARY_DIR}/PingTool.desktop
            @ONLY
        )
        install(FILES ${CMAKE_CURRENT_BINARY_DIR}/PingTool.desktop
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
        )
    endif()
endif()

# Instalar toda la carpeta packaging/ preservando permisos
#       (install.sh y uninstall.sh son ejecutables)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/packaging)
    install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/packaging/
        DESTINATION ${CMAKE_INSTALL_DATADIR}/PingTool/packaging
        USE_SOURCE_PERMISSIONS
    )
endif()