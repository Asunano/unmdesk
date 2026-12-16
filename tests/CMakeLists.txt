find_package(Qt6 6.4 REQUIRED COMPONENTS Test)

# 模拟 server 的可执行文件：文件名以 unblock 开头，且与测试程序输出到同一目录，
# 这样 ServerManager::findProgram() 的“可执行文件”形态就能探测到它。
add_executable(unblock_fake fakeserver.cpp)

add_executable(test_config test_config.cpp)
target_link_libraries(test_config PRIVATE Qt6::Test Qt6::Core)
target_include_directories(test_config PRIVATE "${CMAKE_SOURCE_DIR}/src")
add_test(NAME config COMMAND test_config)

add_executable(test_servermanager
    test_servermanager.cpp
    "${CMAKE_SOURCE_DIR}/src/core/servermanager.cpp"
    "${CMAKE_SOURCE_DIR}/src/core/servermanager.h"
)
target_link_libraries(test_servermanager PRIVATE Qt6::Test Qt6::Core)
target_include_directories(test_servermanager PRIVATE "${CMAKE_SOURCE_DIR}/src")
add_dependencies(test_servermanager unblock_fake)
add_test(NAME servermanager COMMAND test_servermanager)
