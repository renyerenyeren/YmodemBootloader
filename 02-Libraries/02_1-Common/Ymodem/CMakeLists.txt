cmake_minimum_required(VERSION 3.22)

# 定义 Ymodem 驱动库
add_library(Ymodem STATIC)

# 添加 Ymodem 模块的源文件
target_sources(Ymodem PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Ymodem.c
        ${CMAKE_CURRENT_SOURCE_DIR}/Ymodem_port.c
)

# 暴露 Ymodem 模块的头文件路径
target_include_directories(Ymodem PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/
)

# 链接依赖库（根据实际需求添加，例如硬件驱动库）
target_link_libraries(Ymodem PRIVATE
        STM32_Drivers
)