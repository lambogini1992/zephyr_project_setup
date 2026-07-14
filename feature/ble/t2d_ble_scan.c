#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/logging/log.h>

#include "t2d_ble_scan.h"
#include "t2d_storage.h"

LOG_MODULE_REGISTER(t2d_ble_scan, LOG_LEVEL_INF);

static bool scanning;

static void advertisement_received(const bt_addr_le_t *addr, int8_t rssi,
				  uint8_t type, struct net_buf_simple *ad)
{
	char address[BT_ADDR_LE_STR_LEN];
	int err;

	bt_addr_le_to_str(addr, address, sizeof(address));
	LOG_INF("BLE %s RSSI %d dBm, type 0x%02x, AD %u bytes",
		address, rssi, type, ad->len);

	err = t2d_storage_append_advertisement(address, rssi, ad->data, ad->len);
	if (err) {
		LOG_WRN("Failed to store BLE advertisement: %d", err);
	}
}

int t2d_ble_scan_start(void)
{
	struct bt_le_scan_param param = {
		.type = BT_LE_SCAN_TYPE_ACTIVE,
		.options = IS_ENABLED(CONFIG_T2D_BLE_FILTER_DUPLICATES) ?
			BT_LE_SCAN_OPT_FILTER_DUPLICATE : 0,
		.interval = BT_GAP_SCAN_FAST_INTERVAL,
		.window = BT_GAP_SCAN_FAST_WINDOW,
		.timeout = 0,
	};
	int err;

	if (scanning) {
		return 0;
	}

	err = bt_enable(NULL);
	if (err && err != -EALREADY) {
		return err;
	}

	err = bt_le_scan_start(&param, advertisement_received);
	if (!err) {
		scanning = true;
		LOG_INF("BLE central scan started");
	}

	return err;
}

int t2d_ble_scan_stop(void)
{
	int err;

	if (!scanning) {
		return 0;
	}

	err = bt_le_scan_stop();
	if (!err) {
		scanning = false;
		LOG_INF("BLE central scan stopped");
	}

	return err;
}
