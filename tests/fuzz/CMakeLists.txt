cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(plejd_fuzz)

set(PLEJD_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../src)
target_include_directories(app PRIVATE
	${PLEJD_SRC}
	${CMAKE_CURRENT_SOURCE_DIR}/../unit/fixtures
)
set(MATTER_ROOT ${ZEPHYR_BASE}/../modules/lib/matter)
target_include_directories(app BEFORE PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/../unit/stubs
)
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
	src/main.cpp
	src/network.cpp
	src/runner.c
	${PLEJD_SRC}/device_map.cpp
	${PLEJD_SRC}/plejd/auth.cpp
	${PLEJD_SRC}/plejd/crypto.cpp
	${PLEJD_SRC}/plejd/plejd_state.cpp
	${PLEJD_SRC}/plejd/plejd_thermostat.cpp
)
