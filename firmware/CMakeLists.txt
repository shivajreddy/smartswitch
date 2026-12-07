#
# SmartSwitch firmware - Matter over Thread retrofit switch actuator
# Built on the nRF Connect SDK Matter add-on (ncs-matter).
#
# SPDX-License-Identifier: MIT
#

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr HINTS $ENV{ZEPHYR_BASE})

project(smartswitch)

# Shared Matter application helpers from the Matter add-on (board, task executor, Matter init, ...).
include(${ZEPHYR_NCS_MATTER_MODULE_DIR}/cmake/sample.cmake)

ncs_get_zap_parent_dir(ZAP_PARENT_DIR)

target_include_directories(app PRIVATE
	src
	${ZAP_PARENT_DIR}
)

target_sources(app PRIVATE
	src/main.cpp
	src/app_task.cpp
	src/actuator.cpp
	src/state_sensor.cpp
	src/battery.cpp
	src/settings_store.cpp
	src/zcl_callbacks.cpp
)

target_sources_ifdef(CONFIG_SHELL app PRIVATE src/shell_cmds.cpp)

ncs_configure_data_model()
