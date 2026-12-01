cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(plejd_unit_tests)

set(PLEJD_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../src)

# Fixtures provide the generated device_map_data.h with synthetic data.
target_include_directories(app PRIVATE ${PLEJD_SRC} ${CMAKE_CURRENT_SOURCE_DIR}/fixtures)

# Matter ID and enum headers are real; the bridged device base class and a few
# stack headers are replaced by stubs, which must come first in the include path.
set(MATTER_ROOT ${ZEPHYR_BASE}/../modules/lib/matter)
target_include_directories(app BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/stubs)
target_include_directories(app PRIVATE
	${MATTER_ROOT}/src
	${MATTER_ROOT}/src/include
	${MATTER_ROOT}/src/app
	${MATTER_ROOT}/zzz_generated/app-common
)
target_compile_definitions(app PRIVATE
	CHIP_SYSTEM_CONFIG_USE_SOCKETS=1
	CHIP_SYSTEM_CONFIG_USE_LWIP=0
	CHIP_SYSTEM_CONFIG_USE_NETWORK_FRAMEWORK=0
	CHIP_SYSTEM_CONFIG_USE_OPENTHREAD_ENDPOINT=0
)

target_sources(app PRIVATE
	src/matter_fakes.cpp
	src/plejd_light_device_test.cpp
	src/plejd_scene_device_test.cpp
	src/plejd_motion_device_test.cpp
	src/plejd_thermostat_device_test.cpp
	src/plejd_thermostat_setpoint_test.cpp
	src/plejd_provider_test.cpp
	src/plejd_matter_startup_test.cpp
	src/plejd_groups_handler_test.cpp
	src/auth_test.cpp
	src/color_temperature_test.cpp
	src/device_map_test.cpp
	src/discovery_test.cpp
	src/discovery_access.cpp
	src/plejd_crypto_test.cpp
	src/plejd_crypto_access.cpp
	src/monitor_test.cpp
	src/monitor_access.cpp
	src/plejd_state_test.cpp
	src/watchdog_test.cpp
	src/watchdog_access.cpp
	src/watchdog_device.c
	src/thermostat_test.cpp
	${PLEJD_SRC}/plejd/auth.cpp
	${PLEJD_SRC}/device_map.cpp
	${PLEJD_SRC}/plejd/crypto.cpp
	${PLEJD_SRC}/plejd/plejd_state.cpp
	${PLEJD_SRC}/plejd/plejd_thermostat.cpp
)

# Lets tests force PSA calls to fail.
zephyr_ld_options(-Wl,--wrap=psa_hash_compute)
zephyr_ld_options(-Wl,--wrap=psa_import_key)
zephyr_ld_options(-Wl,--wrap=psa_cipher_encrypt)
