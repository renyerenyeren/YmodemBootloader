cmake_minimum_required(VERSION 3.10)

# 引入 BootManager 子模块
add_subdirectory(BootManager)

# ------------------------------
# 定义 Tasks 接口库（用于聚合所有 Tasks 组件）
# ------------------------------
# 使用 INTERFACE 关键字，表明这是一个接口库
add_library(Tasks INTERFACE)

# 链接模块（公开链接）
# 任何链接了 "Tasks" 的目标，都会自动链接
target_link_libraries(Tasks INTERFACE
        BootManager

)

# 暴露 Tasks 公共头文件路径（如果 Tasks 目录下有顶层的公共头文件）
target_include_directories(Tasks INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/inc
)