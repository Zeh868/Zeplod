# OSAL port sources
# SPDX-License-Identifier: Apache-2.0

target_sources(app PRIVATE port/zephyr/zepl_os_zephyr_thread.c)
target_compile_definitions(app PUBLIC ZEPL_OS_PORT_ZEPHYR=1)

if(CONFIG_ZEPL_OS_COMMON_REFERENCE)
    target_sources(app PRIVATE
        common/zepl_os_join.c
        common/zepl_os_slab.c
        common/zepl_os_msgq_notify.c
        port/zephyr/zepl_os_zephyr_common.c)
    target_compile_definitions(app PUBLIC ZEPL_OS_PORT_ZEPHYR_COMMON=1)
    target_include_directories(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common)
endif()
