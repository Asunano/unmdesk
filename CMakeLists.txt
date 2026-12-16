cmake_minimum_required(VERSION 3.16)

project(UNMDesk VERSION 0.2.0 LANGUAGES CXX DESCRIPTION "Cross-platform desktop client for UnblockNeteaseMusic")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# 上游 server 版本唯一来源：SERVER_VERSION（打包脚本也读取它）
set(UNMDESK_SERVER_VERSION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/SERVER_VERSION")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${UNMDESK_SERVER_VERSION_FILE}")
file(READ "${UNMDESK_SERVER_VERSION_FILE}" UNMDESK_SERVER_VERSION)
string(STRIP "${UNMDESK_SERVER_VERSION}" UNMDESK_SERVER_VERSION)

if(MSVC)
    # 源码与日志均为 UTF-8，避免 MSVC 按系统代码页解析中文字面量
    add_compile_options(/utf-8)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network)

add_executable(UNMDesk WIN32
    src/main.cpp
    src/core/servermanager.cpp
    src/gui/mainwindow.cpp
    src/gui/sourcedialog.cpp
)

target_link_libraries(UNMDesk PRIVATE Qt6::Widgets Qt6::Network)
target_include_directories(UNMDesk PRIVATE src)

if(WIN32)
    target_compile_definitions(UNMDesk PRIVATE UNICODE _UNICODE)
endif()

target_compile_definitions(UNMDesk PRIVATE
    UNMDESK_VERSION="${PROJECT_VERSION}"
    UNMDESK_SERVER_VERSION="${UNMDESK_SERVER_VERSION}"
)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
