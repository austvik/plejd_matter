cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(plejd_unit_tests)

set(PLEJD_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../src)

# Fixtures provide the generated device_map_data.h with synthetic data.
target_include_directories(app PRIVATE ${PLEJD_SRC} ${CMAKE_CURRENT_SOURCE_DIR}/fixtures)

target_sources(app PRIVATE
	src/auth_test.cpp
	src/color_temperature_test.cpp
	src/device_map_test.cpp
	src/discovery_test.cpp
	src/discovery_access.c
	src/plejd_bridge_test.cpp
	src/plejd_crypto_test.cpp
	src/plejd_crypto_access.c
	src/monitor_test.cpp
	src/monitor_access.c
	src/plejd_state_test.cpp
	src/plejd_state_access.c
	src/watchdog_test.cpp
	src/watchdog_access.c
	src/thermostat_test.cpp
	${PLEJD_SRC}/auth.c
	${PLEJD_SRC}/device_map.c
	${PLEJD_SRC}/plejd_bridge.c
	${PLEJD_SRC}/plejd_thermostat.c
	${PLEJD_SRC}/plejd_uuids.c
)

# Lets tests force PSA calls to fail.
zephyr_ld_options(-Wl,--wrap=psa_hash_compute)
zephyr_ld_options(-Wl,--wrap=psa_import_key)
zephyr_ld_options(-Wl,--wrap=psa_cipher_encrypt)
