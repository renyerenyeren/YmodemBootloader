cmake_minimum_required(VERSION 3.22)

# 定义 BootManager 驱动库
add_library(BootManager STATIC)

# 添加 BootManager 模块的源文件
target_sources(BootManager PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/BootManager.c
)

# 暴露 BootManager 模块的头文件路径
target_include_directories(BootManager PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/
)

# 链接依赖库（根据实际需求添加，例如硬件驱动库）
target_link_libraries(BootManager PRIVATE
        # 链接硬件驱动库
        bsp
        libraries
        STM32_Drivers
)