# FreeRTOS OSAL conformance build. Not added from the repository root CMake.
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20)

project(zepl_os_freertos_tests C)

if(NOT FREERTOS_KERNEL_PATH)
    message(FATAL_ERROR "FREERTOS_KERNEL_PATH is required")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

set(FREERTOS_PORT GCC_POSIX CACHE STRING "FreeRTOS port" FORCE)
set(FREERTOS_HEAP "4" CACHE STRING "FreeRTOS heap implementation" FORCE)

add_library(freertos_config INTERFACE)
target_include_directories(freertos_config SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(freertos_config INTERFACE projCOVERAGE_TEST=0)

add_subdirectory(${FREERTOS_KERNEL_PATH} ${CMAKE_BINARY_DIR}/freertos_kernel)

set(ZEPL_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)

add_executable(zepl_os_freertos_tests
    zepl_os_freertos_main.c
    ${ZEPL_ROOT}/src/osal/port/freertos/zepl_os_freertos_thread.c
    ${ZEPL_ROOT}/src/osal/port/freertos/zepl_os_freertos_sync.c
    ${ZEPL_ROOT}/src/osal/port/freertos/zepl_os_freertos_msgq.c
    ${ZEPL_ROOT}/src/osal/port/freertos/zepl_os_freertos_time.c
    ${ZEPL_ROOT}/src/osal/common/zepl_os_join.c
    ${ZEPL_ROOT}/src/osal/common/zepl_os_slab.c
    ${ZEPL_ROOT}/src/osal/common/zepl_os_init.c
    ${ZEPL_ROOT}/tests/osal/test_osal_conformance.c
)

target_include_directories(zepl_os_freertos_tests PRIVATE
    ${ZEPL_ROOT}/include
    ${ZEPL_ROOT}/src/osal/common
    ${ZEPL_ROOT}/tests/compat
)

target_compile_definitions(zepl_os_freertos_tests PRIVATE ZEPL_OS_PORT_FREERTOS=1 _GNU_SOURCE)
target_compile_options(zepl_os_freertos_tests PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(zepl_os_freertos_tests PRIVATE freertos_kernel)

find_package(Threads REQUIRED)
target_link_libraries(zepl_os_freertos_tests PRIVATE Threads::Threads)
