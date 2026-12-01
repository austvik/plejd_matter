cmake_minimum_required(VERSION 3.20.0)

set(EXTRA_DTC_OVERLAY_FILE "${CMAKE_CURRENT_SOURCE_DIR}/app.overlay")

find_program(PLEJD_GIT_EXECUTABLE git REQUIRED)
set(PLEJD_NRF_MATTER_PATCH
	"${CMAKE_CURRENT_SOURCE_DIR}/patches/nrf-matter-basic-information.patch")
execute_process(
	COMMAND "${PLEJD_GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}/nrf"
		apply --check "${PLEJD_NRF_MATTER_PATCH}"
	RESULT_VARIABLE PLEJD_NRF_PATCH_CHECK_RESULT
)
if(PLEJD_NRF_PATCH_CHECK_RESULT EQUAL 0)
	execute_process(
		COMMAND "${PLEJD_GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}/nrf"
			apply "${PLEJD_NRF_MATTER_PATCH}"
		RESULT_VARIABLE PLEJD_NRF_PATCH_RESULT
		ERROR_VARIABLE PLEJD_NRF_PATCH_ERROR
	)
	if(NOT PLEJD_NRF_PATCH_RESULT EQUAL 0)
		message(FATAL_ERROR
			"Could not apply the Plejd Matter bridge patch: ${PLEJD_NRF_PATCH_ERROR}")
	endif()
else()
	execute_process(
		COMMAND "${PLEJD_GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}/nrf"
			apply --reverse --check "${PLEJD_NRF_MATTER_PATCH}"
		RESULT_VARIABLE PLEJD_NRF_PATCH_REVERSE_CHECK_RESULT
	)
	if(NOT PLEJD_NRF_PATCH_REVERSE_CHECK_RESULT EQUAL 0)
		# Upgrade the earlier version of this patch without reverting other SDK changes.
		file(READ "${PLEJD_NRF_MATTER_PATCH}" PLEJD_NRF_PATCH_CONTENT)
		string(REPLACE "\"Plejd Matter Bridge\"" "\"Plejd\""
			PLEJD_NRF_OLD_PATCH_CONTENT "${PLEJD_NRF_PATCH_CONTENT}")
		set(PLEJD_NRF_OLD_PATCH "${CMAKE_CURRENT_BINARY_DIR}/plejd-nrf-old.patch")
		file(WRITE "${PLEJD_NRF_OLD_PATCH}" "${PLEJD_NRF_OLD_PATCH_CONTENT}")
		execute_process(
			COMMAND "${PLEJD_GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}/nrf"
				apply --reverse --check "${PLEJD_NRF_OLD_PATCH}"
			RESULT_VARIABLE PLEJD_NRF_OLD_PATCH_CHECK_RESULT
		)
		if(NOT PLEJD_NRF_OLD_PATCH_CHECK_RESULT EQUAL 0)
			message(FATAL_ERROR
				"The NCS submodule does not match the Plejd Matter bridge patch.")
		endif()
		execute_process(
			COMMAND "${PLEJD_GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}/nrf"
				apply --unidiff-zero "${CMAKE_CURRENT_SOURCE_DIR}/patches/nrf-matter-vendor-upgrade.patch"
			RESULT_VARIABLE PLEJD_NRF_UPGRADE_RESULT
			ERROR_VARIABLE PLEJD_NRF_UPGRADE_ERROR
		)
		if(NOT PLEJD_NRF_UPGRADE_RESULT EQUAL 0)
			message(FATAL_ERROR
				"Could not upgrade the Plejd Matter bridge patch: ${PLEJD_NRF_UPGRADE_ERROR}")
		endif()
	endif()
endif()

set(PLEJD_NRF_LOG_PATCH
	"${CMAKE_CURRENT_SOURCE_DIR}/patches/nrf-matter-bridge-logging.patch")
execute_process(
	COMMAND "${PLEJD_GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}/nrf"
		apply --check "${PLEJD_NRF_LOG_PATCH}"
	RESULT_VARIABLE PLEJD_NRF_LOG_PATCH_CHECK_RESULT
	ERROR_QUIET
)
if(PLEJD_NRF_LOG_PATCH_CHECK_RESULT EQUAL 0)
	execute_process(
		COMMAND "${PLEJD_GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}/nrf"
			apply "${PLEJD_NRF_LOG_PATCH}"
		RESULT_VARIABLE PLEJD_NRF_LOG_PATCH_RESULT
		ERROR_VARIABLE PLEJD_NRF_LOG_PATCH_ERROR
	)
	if(NOT PLEJD_NRF_LOG_PATCH_RESULT EQUAL 0)
		message(FATAL_ERROR
			"Could not apply the Matter bridge logging patch: ${PLEJD_NRF_LOG_PATCH_ERROR}")
	endif()
else()
	execute_process(
		COMMAND "${PLEJD_GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}/nrf"
			apply --reverse --check "${PLEJD_NRF_LOG_PATCH}"
		RESULT_VARIABLE PLEJD_NRF_LOG_PATCH_REVERSE_CHECK_RESULT
		ERROR_QUIET
	)
	if(NOT PLEJD_NRF_LOG_PATCH_REVERSE_CHECK_RESULT EQUAL 0)
		message(FATAL_ERROR
			"The NCS submodule does not match the Matter bridge logging patch.")
	endif()
endif()

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
find_package(Python3 REQUIRED COMPONENTS Interpreter)

project(plejd_matter_gateway)

# Do not include Matter's enable-gnu-std.cmake: it overrides Zephyr's C++20 selection.
include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/source_common.cmake)
include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/data_model.cmake)
include(${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/cmake/zap_helpers.cmake)

set(PLEJD_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(PLEJD_ZAP_FILE "${PLEJD_GENERATED_DIR}/bridge.zap")
set(PLEJD_CONFIG_HEADER "${PLEJD_GENERATED_DIR}/plejd_config.h")
set(PLEJD_CONFIG_SOURCE "${PLEJD_GENERATED_DIR}/plejd_config.cpp")
set(PLEJD_DEVICE_MAP_HEADER "${PLEJD_GENERATED_DIR}/device_map_data.h")
set(PLEJD_ZAPGEN_DIR
	"${CMAKE_BINARY_DIR}/gen/matter-data-model-zapgen/zapgen/app-templates")
set(PLEJD_ENV_FILE "${CMAKE_CURRENT_SOURCE_DIR}/.env.local")
set(PLEJD_DIAGNOSTICS_FILE "${CMAKE_CURRENT_SOURCE_DIR}/config_entry-plejd.json")
set(PLEJD_BRIDGE_ZAP_FILE
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/default_zap/bridge.zap")
set(PLEJD_BRIDGE_MATTER_FILE
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/default_zap/bridge.matter")
set(PLEJD_DIMMABLE_LIGHT_ZAP_FILE
	"${ZEPHYR_NRF_MODULE_DIR}/samples/matter/light_bulb/src/default_zap/light_bulb.zap")
set(PLEJD_DIMMABLE_LIGHT_MATTER_FILE
	"${ZEPHYR_NRF_MODULE_DIR}/samples/matter/light_bulb/src/default_zap/light_bulb.matter")
set(PLEJD_TUNABLE_WHITE_LIGHT_ZAP_FILE
	"${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/examples/chef/devices/rootnode_colortemperaturelight_hbUnzYVeyn.zap")
set(PLEJD_TUNABLE_WHITE_LIGHT_MATTER_FILE
	"${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/examples/chef/devices/rootnode_colortemperaturelight_hbUnzYVeyn.matter")
set(PLEJD_THERMOSTAT_ZAP_FILE
	"${ZEPHYR_NRF_MODULE_DIR}/samples/matter/thermostat/src/default_zap/thermostat.zap")
set(PLEJD_THERMOSTAT_MATTER_FILE
	"${ZEPHYR_NRF_MODULE_DIR}/samples/matter/thermostat/src/default_zap/thermostat.matter")
set(PLEJD_TEMPERATURE_SENSOR_ZAP_FILE
	"${ZEPHYR_NRF_MODULE_DIR}/samples/matter/temperature_sensor/src/default_zap/temperature_sensor.zap")
set(PLEJD_TEMPERATURE_SENSOR_MATTER_FILE
	"${ZEPHYR_NRF_MODULE_DIR}/samples/matter/temperature_sensor/src/default_zap/temperature_sensor.matter")
set(PLEJD_OCCUPANCY_ZAP_FILE
	"${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/examples/chef/devices/rootnode_occupancysensor_iHyVgifZuo.zap")
set(PLEJD_OCCUPANCY_MATTER_FILE
	"${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/examples/chef/devices/rootnode_occupancysensor_iHyVgifZuo.matter")

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
	"${PLEJD_ENV_FILE}"
	"${PLEJD_DIAGNOSTICS_FILE}"
	"${CMAKE_CURRENT_SOURCE_DIR}/scripts/generate_plejd_config.py"
	"${CMAKE_CURRENT_SOURCE_DIR}/scripts/generate_plejd_zap.py"
	"${PLEJD_BRIDGE_ZAP_FILE}"
	"${PLEJD_BRIDGE_MATTER_FILE}"
	"${PLEJD_DIMMABLE_LIGHT_ZAP_FILE}"
	"${PLEJD_DIMMABLE_LIGHT_MATTER_FILE}"
	"${PLEJD_TUNABLE_WHITE_LIGHT_ZAP_FILE}"
	"${PLEJD_TUNABLE_WHITE_LIGHT_MATTER_FILE}"
	"${PLEJD_THERMOSTAT_ZAP_FILE}"
	"${PLEJD_THERMOSTAT_MATTER_FILE}"
	"${PLEJD_TEMPERATURE_SENSOR_ZAP_FILE}"
	"${PLEJD_TEMPERATURE_SENSOR_MATTER_FILE}"
	"${PLEJD_OCCUPANCY_ZAP_FILE}"
	"${PLEJD_OCCUPANCY_MATTER_FILE}")

file(MAKE_DIRECTORY "${PLEJD_GENERATED_DIR}")
execute_process(
	COMMAND "${Python3_EXECUTABLE}"
		"${CMAKE_CURRENT_SOURCE_DIR}/scripts/generate_plejd_zap.py"
		--bridge-zap "${PLEJD_BRIDGE_ZAP_FILE}"
		--dimmable-light-zap "${PLEJD_DIMMABLE_LIGHT_ZAP_FILE}"
		--tunable-white-light-zap "${PLEJD_TUNABLE_WHITE_LIGHT_ZAP_FILE}"
		--thermostat-zap "${PLEJD_THERMOSTAT_ZAP_FILE}"
		--temperature-sensor-zap "${PLEJD_TEMPERATURE_SENSOR_ZAP_FILE}"
		--occupancy-zap "${PLEJD_OCCUPANCY_ZAP_FILE}"
		--output "${PLEJD_ZAP_FILE}"
		--bridge-matter "${PLEJD_BRIDGE_MATTER_FILE}"
		--dimmable-light-matter "${PLEJD_DIMMABLE_LIGHT_MATTER_FILE}"
		--tunable-white-light-matter "${PLEJD_TUNABLE_WHITE_LIGHT_MATTER_FILE}"
		--thermostat-matter "${PLEJD_THERMOSTAT_MATTER_FILE}"
		--temperature-sensor-matter "${PLEJD_TEMPERATURE_SENSOR_MATTER_FILE}"
		--occupancy-matter "${PLEJD_OCCUPANCY_MATTER_FILE}"
		--output-matter "${PLEJD_GENERATED_DIR}/bridge.matter"
	RESULT_VARIABLE PLEJD_ZAP_RESULT
	ERROR_VARIABLE PLEJD_ZAP_ERROR
)
if(NOT PLEJD_ZAP_RESULT EQUAL 0)
	message(FATAL_ERROR
		"Could not generate the Plejd Matter ZAP configuration: ${PLEJD_ZAP_ERROR}")
endif()
set(CONFIG_NCS_SAMPLE_MATTER_ZAP_FILE_PATH "${PLEJD_ZAP_FILE}")
ncs_get_zap_parent_dir(ZAP_PARENT_DIR)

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
	"${PLEJD_ZAPGEN_DIR}"
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core"
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core/util"
)
target_sources(app PRIVATE
	src/plejd/auth.cpp
	src/device_map.cpp
	src/plejd/discovery.cpp
	src/main.cpp
	src/matter/plejd_matter_endpoints.cpp
	src/matter/plejd_matter.cpp
	src/plejd/plejd_thermostat.cpp
	src/plejd/monitor.cpp
	src/plejd/crypto.cpp
	src/plejd/plejd_state.cpp
	src/watchdog.cpp
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core/bridge_manager.cpp"
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core/bridge_storage_manager.cpp"
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core/bridged_device_data_provider.cpp"
	"${ZEPHYR_NRF_MODULE_DIR}/applications/matter_bridge/src/core/matter_bridged_device.cpp"
	"${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/src/binding/binding_handler.cpp"
	"${PLEJD_CONFIG_SOURCE}"
)

set(ENV{PYTHONPATH}
	"${CMAKE_CURRENT_SOURCE_DIR}/scripts/matter_codegen:$ENV{PYTHONPATH}")
chip_configure_data_model(matter-data-model
	ZAP_FILE "${PLEJD_ZAP_FILE}"
	ZCL_PATH "${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/src/app/zap-templates/zcl/zcl.json")
