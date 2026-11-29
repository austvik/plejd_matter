cmake_minimum_required(VERSION 3.20.0)

set(EXTRA_DTC_OVERLAY_FILE "${CMAKE_CURRENT_SOURCE_DIR}/app.overlay")

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
find_package(Python3 REQUIRED COMPONENTS Interpreter)

project(plejd_matter_gateway)

include(${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/config/nrfconnect/app/enable-gnu-std.cmake)
include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/source_common.cmake)
include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/data_model.cmake)
include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/zap_helpers.cmake)
ncs_get_zap_parent_dir(ZAP_PARENT_DIR)

set(PLEJD_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(PLEJD_CONFIG_HEADER "${PLEJD_GENERATED_DIR}/plejd_config.h")
set(PLEJD_CONFIG_SOURCE "${PLEJD_GENERATED_DIR}/plejd_config.c")
set(PLEJD_DEVICE_MAP_HEADER "${PLEJD_GENERATED_DIR}/device_map_data.h")
set(PLEJD_ENV_FILE "${CMAKE_CURRENT_SOURCE_DIR}/.env.local")
set(PLEJD_DIAGNOSTICS_FILE "${CMAKE_CURRENT_SOURCE_DIR}/config_entry-plejd.json")

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
	"${PLEJD_ENV_FILE}"
	"${PLEJD_DIAGNOSTICS_FILE}"
	"${CMAKE_CURRENT_SOURCE_DIR}/scripts/generate_plejd_config.py")

file(MAKE_DIRECTORY "${PLEJD_GENERATED_DIR}")
execute_process(
	COMMAND "${Python3_EXECUTABLE}"
		"${CMAKE_CURRENT_SOURCE_DIR}/scripts/generate_plejd_config.py"
		--env-file "${PLEJD_ENV_FILE}"
		--diagnostics "${PLEJD_DIAGNOSTICS_FILE}"
		--config-header "${PLEJD_CONFIG_HEADER}"
		--config-source "${PLEJD_CONFIG_SOURCE}"
		--device-map "${PLEJD_DEVICE_MAP_HEADER}"
	RESULT_VARIABLE PLEJD_CONFIG_RESULT
	ERROR_VARIABLE PLEJD_CONFIG_ERROR
)
if(NOT PLEJD_CONFIG_RESULT EQUAL 0)
	message(FATAL_ERROR
		"Could not generate local Plejd build configuration. Check .env.local and config_entry-plejd.json.")
endif()

target_include_directories(app PRIVATE
	"${PLEJD_GENERATED_DIR}"
	src
	"${ZAP_PARENT_DIR}"
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core"
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core/util"
)
target_sources(app PRIVATE
	src/auth.c
	src/device_map.c
	src/discovery.c
	src/main.c
	src/plejd_matter.cpp
	src/monitor.c
	src/plejd.c
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core/bridge_manager.cpp"
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core/bridge_storage_manager.cpp"
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core/bridged_device_data_provider.cpp"
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core/matter_bridged_device.cpp"
	"${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/src/binding/binding_handler.cpp"
	"${PLEJD_CONFIG_SOURCE}"
)

set(ENV{PYTHONPATH}
	"${CMAKE_CURRENT_SOURCE_DIR}/scripts/matter_codegen:$ENV{PYTHONPATH}")
ncs_configure_data_model()
