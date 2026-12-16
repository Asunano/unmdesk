find_package(Qt6 6.4 REQUIRED COMPONENTS Test)

# 模拟 server 的可执行文件：文件名以 unblock 开头，且与测试程序输出到同一目录，
# 这样 ServerManager::findProgram() 的“可执行文件”形态就能探测到它。
add_executable(unblock_fake fakeserver.cpp)

add_executable(test_config test_config.cpp)
target_link_libraries(test_config PRIVATE Qt6::Test Qt6::Core)
target_include_directories(test_config PRIVATE "${CMAKE_SOURCE_DIR}/src")
add_test(NAME config COMMAND test_config)

add_executable(test_certhelpers
    test_certhelpers.cpp
    "${CMAKE_SOURCE_DIR}/src/core/certhelpers.h"
)
target_link_libraries(test_certhelpers PRIVATE Qt6::Test Qt6::Core Qt6::Network)
target_include_directories(test_certhelpers PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_definitions(test_certhelpers PRIVATE
    UNMDESK_TEST_CERT_FILE="${CMAKE_CURRENT_SOURCE_DIR}/data/ca.crt"
)
add_test(NAME certhelpers COMMAND test_certhelpers)

add_executable(test_servermanager
    test_servermanager.cpp
    "${CMAKE_SOURCE_DIR}/src/core/servermanager.cpp"
    "${CMAKE_SOURCE_DIR}/src/core/servermanager.h"
)
target_link_libraries(test_servermanager PRIVATE Qt6::Test Qt6::Core Qt6::Network)
target_include_directories(test_servermanager PRIVATE "${CMAKE_SOURCE_DIR}/src")
add_dependencies(test_servermanager unblock_fake)
add_test(NAME servermanager COMMAND test_servermanager)
