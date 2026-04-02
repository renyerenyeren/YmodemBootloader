cmake_minimum_required(VERSION 3.22)

# 定义 aes 驱动库
add_library(aes STATIC)

# 添加 aes 模块的源文件
target_sources(aes PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/AES.c
)

# 暴露 aes 模块的头文件路径
target_include_directories(aes PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/
)

# 链接依赖库（根据实际需求添加，例如硬件驱动库）
target_link_libraries(aes PRIVATE
)