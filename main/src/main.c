#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "t2d_ble_scan.h"
#include "t2d_network.h"
#include "t2d_storage.h"

LOG_MODULE_REGISTER(t2d, LOG_LEVEL_INF);

int main(void)
{
	int err;

	LOG_INF("T2D Tracker application started on %s",
		IS_ENABLED(CONFIG_T2D_UART_VCOM1) ? "VCOM1" : "VCOM0");

	err = t2d_storage_init();
	if (err) {
		LOG_ERR("LittleFS initialization failed: %d", err);
	}

	err = t2d_network_init();
	if (err) {
		LOG_WRN("Wi-Fi auto-connect was not started: %d", err);
	}

	err = t2d_ble_scan_start();
	if (err) {
		LOG_ERR("BLE scan start failed: %d", err);
	}

	LOG_INF("Use `wifi` shell commands to provision/connect, then `t2d help`");
	return 0;
}
