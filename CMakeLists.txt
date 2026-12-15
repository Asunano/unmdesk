cmake_minimum_required(VERSION 3.16)

project(UNMDesk VERSION 0.1.6 LANGUAGES CXX DESCRIPTION "Cross-platform desktop client for UnblockNeteaseMusic")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)

add_executable(UNMDesk WIN32
    src/main.cpp
    src/core/servermanager.cpp
    src/gui/configdialog.cpp
    src/gui/mainwindow.cpp
)

target_link_libraries(UNMDesk PRIVATE Qt6::Widgets)
target_include_directories(UNMDesk PRIVATE src)

if(WIN32)
    target_compile_definitions(UNMDesk PRIVATE UNICODE _UNICODE)
endif()

# 更新检查定义（后续接入 Updater 用）
target_compile_definitions(UNMDesk PRIVATE
    UNMDESK_VERSION="${PROJECT_VERSION}"
    UNMDESK_UPDATES_URL="https://raw.githubusercontent.com/Asunano/unmdesk/main/update.json"
)
