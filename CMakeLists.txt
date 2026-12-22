cmake_minimum_required(VERSION 3.10)
project(digital_image_processing_platform VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (MSVC)
    add_compile_options(/utf-8 /W3)
else()
    add_compile_options(-Wall -Wextra -O2)
endif()

file(GLOB DIP_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_executable(dip_platform ${DIP_SOURCES})
target_include_directories(dip_platform PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

# 平台默认把 web 目录与数据目录放在可执行文件同级，编译后自动拷贝前端资源
add_custom_command(TARGET dip_platform POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/web
            $<TARGET_FILE_DIR:dip_platform>/web)
