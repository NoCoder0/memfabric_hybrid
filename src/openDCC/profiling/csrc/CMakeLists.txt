#
# Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
# MemFabric_Hybrid is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#      http://license.coscl.org.cn/MulanPSL2
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.
#
###########################################################################
## target objects
# 源文件基于本文件所在目录收集，避免父作用域变量为空或错误时 glob 静默返回空列表，
# 空列表会让 OBJECT 库退化成"没有源文件"，最终报出难以定位的 'No SOURCES given to target'
# root objects, the common profiling entry and options which are used by the sub directories
file(GLOB ROOT_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
if (NOT ROOT_SRCS)
    message(FATAL_ERROR "No cpp source found under ${CMAKE_CURRENT_SOURCE_DIR}")
endif ()
add_library(profiling_root_objects OBJECT ${ROOT_SRCS})
target_compile_options(profiling_root_objects PRIVATE -fPIC)

# recorder objects, the profile points and their combiner
file(GLOB_RECURSE RECORDER_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/recorder/*.cpp)
if (NOT RECORDER_SRCS)
    message(FATAL_ERROR "No cpp source found under ${CMAKE_CURRENT_SOURCE_DIR}/recorder")
endif ()
add_library(profiling_recorder_objects OBJECT ${RECORDER_SRCS})
target_compile_options(profiling_recorder_objects PRIVATE -fPIC)

# viewer objects, the rest server and the rest viewer
file(GLOB_RECURSE VIEWER_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/viewer/*.cpp)
if (NOT VIEWER_SRCS)
    message(FATAL_ERROR "No cpp source found under ${CMAKE_CURRENT_SOURCE_DIR}/viewer")
endif ()
add_library(profiling_viewer_objects OBJECT ${VIEWER_SRCS})
target_compile_options(profiling_viewer_objects PRIVATE -fPIC)

# append the profiling objects to the single openDCC shared library
list(APPEND OPENDCC_ALL_OBJECTS
        $<TARGET_OBJECTS:profiling_root_objects>
        $<TARGET_OBJECTS:profiling_recorder_objects>
        $<TARGET_OBJECTS:profiling_viewer_objects>
)
set(OPENDCC_ALL_OBJECTS ${OPENDCC_ALL_OBJECTS} PARENT_SCOPE)

###########################################################################
## libraries
# static library
add_library(openDCC_profiling_static STATIC
        $<TARGET_OBJECTS:profiling_root_objects>
        $<TARGET_OBJECTS:profiling_recorder_objects>
        $<TARGET_OBJECTS:profiling_viewer_objects>
)
set_target_properties(openDCC_profiling_static PROPERTIES OUTPUT_NAME "mf_opendcc_profiling")
