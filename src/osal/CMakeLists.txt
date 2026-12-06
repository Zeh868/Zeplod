# OSAL port sources
# SPDX-License-Identifier: Apache-2.0

target_sources(app PRIVATE port/zephyr/zepl_os_zephyr_thread.c)
target_compile_definitions(app PUBLIC ZEPL_OS_PORT_ZEPHYR=1)
