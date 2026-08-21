cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(esp32_gateway)

# 添加必要的组件 (如果可用)
set(EXTRA_COMPONENT_DIRS $ENV{IDF_PATH}/examples/common_components)

