# SPDX-License-Identifier: Apache-2.0
#
# NCS normally names its repository directory `nrf`.  This project retains the
# requested `sdk-nrf` directory, so Zephyr derives the module name `sdk-nrf`.
# Provide its generated Kconfig variables and the NCS module directory alias
# without modifying the downloaded SDK tree.

get_filename_component(T2D_PROJECT_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(T2D_NRF_DIR "${T2D_PROJECT_DIR}/dependencies/sdk-nrf")

set(ZEPHYR_SDK_NRF_KCONFIG "${T2D_NRF_DIR}/Kconfig.nrf")
set(SYSBUILD_SDK_NRF_KCONFIG "${T2D_NRF_DIR}/sysbuild/Kconfig.sysbuild")
set(ZEPHYR_NRF_MODULE_DIR "${T2D_NRF_DIR}")

# MCUboot and NCS Kconfig files consume this legacy NCS alias directly.
list(APPEND ZEPHYR_KCONFIG_MODULES_DIR
  "ZEPHYR_NRF_MODULE_DIR=${T2D_NRF_DIR}"
)
