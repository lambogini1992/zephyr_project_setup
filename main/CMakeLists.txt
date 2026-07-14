cmake_minimum_required(VERSION 3.20.0)

# Custom boards are kept at the workspace root. BOARD_ROOT names the parent
# directory that contains `boards/`, not the `boards/` directory itself.
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(t2d)

target_include_directories(app PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/../feature/include
)

target_sources(app PRIVATE
  src/main.c
  ${CMAKE_CURRENT_LIST_DIR}/../feature/ble/t2d_ble_scan.c
  ${CMAKE_CURRENT_LIST_DIR}/../feature/net/t2d_network.c
  ${CMAKE_CURRENT_LIST_DIR}/../feature/shell/t2d_shell.c
  ${CMAKE_CURRENT_LIST_DIR}/../feature/shell/t2d_uart_route.c
  ${CMAKE_CURRENT_LIST_DIR}/../feature/storage/t2d_storage.c
)
