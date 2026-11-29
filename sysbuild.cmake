list(APPEND mcuboot_DTC_OVERLAY_FILE
     "${CMAKE_CURRENT_LIST_DIR}/sysbuild/mcuboot/boards/nrf54lm20dk_nrf54lm20a_cpuapp.overlay")
list(REMOVE_DUPLICATES mcuboot_DTC_OVERLAY_FILE)
set(mcuboot_DTC_OVERLAY_FILE "${mcuboot_DTC_OVERLAY_FILE}" CACHE INTERNAL "MCUboot overlays" FORCE)
