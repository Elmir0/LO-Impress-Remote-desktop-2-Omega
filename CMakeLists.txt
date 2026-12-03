cmake_minimum_required(VERSION 3.5)

project(VKR VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets Network)

set(PROJECT_SOURCES
        main.cpp
        mainwindow.cpp
        mainwindow.h
        mainwindow.ui
        protocol.h
           protocol.cpp
           server.h
           server.cpp
           TcpServerConnection.h
           TcpServerConnection.cpp
           commandstransmitter.h
           commandstransmitter.cpp
           communicationservice.h
           communicationservice.cpp
           pairingprovider.h
           pairingprovider.cpp
           messagesreceiver.h
           messagesreceiver.cpp
           slideshow.h
           slideshow.cpp
           voicecontroller.h
           voicecontroller.cpp
)

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(VKR
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
        protocol.h protocol.cpp
        server.h server.cpp
        commandstransmitter.h commandstransmitter.cpp
        communicationservice.h communicationservice.cpp
        mainwindow.h mainwindow.cpp
        pairingprovider.h pairingprovider.cpp
        messagesreceiver.h messagesreceiver.cpp
        slideshow.h slideshow.cpp
        serverdiscoverer.h serverdiscoverer.cpp
    )
# Define target properties for Android with Qt 6 as:
#    set_property(TARGET VKR APPEND PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR
#                 ${CMAKE_CURRENT_SOURCE_DIR}/android)
# For more information, see https://doc.qt.io/qt-6/qt-add-executable.html#target-creation
else()
    if(ANDROID)
        add_library(VKR SHARED
            ${PROJECT_SOURCES}
        )
# Define properties for Android with Qt 5 after find_package() calls as:
#    set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
    else()
        add_executable(VKR
            ${PROJECT_SOURCES}
        )
    endif()
endif()

# Папка с голосовым модулем (voice_control.py и модель Vosk)
target_compile_definitions(VKR PRIVATE VOICE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/voice")

target_link_libraries(VKR PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
)

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
if(${QT_VERSION} VERSION_LESS 6.1.0)
  set(BUNDLE_ID_OPTION MACOSX_BUNDLE_GUI_IDENTIFIER com.example.VKR)
endif()
set_target_properties(VKR PROPERTIES
    ${BUNDLE_ID_OPTION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

include(GNUInstallDirs)
install(TARGETS VKR
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(VKR)
endif()
