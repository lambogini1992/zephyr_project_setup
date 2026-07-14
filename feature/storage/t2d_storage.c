#include <errno.h>
#include <string.h>

#include <zephyr/dfu/mcuboot.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/printk.h>

#include "t2d_storage.h"

LOG_MODULE_REGISTER(t2d_storage, LOG_LEVEL_INF);

#define LFS_FSTAB_NODE DT_NODELABEL(lfs0)
#define BLE_LOG_PATH "/lfs/ble/scan.log"
#define URL_PATH "/lfs/network/url.txt"
#define UPDATE_COPY_BUFFER_SIZE 1024

FS_FSTAB_DECLARE_ENTRY(LFS_FSTAB_NODE);
K_MUTEX_DEFINE(storage_lock);

static int ensure_directory(const char *path)
{
	int err = fs_mkdir(path);

	return (err == -EEXIST) ? 0 : err;
}

static int ensure_mounted(void)
{
	struct fs_statvfs stat;
	int err;

	err = fs_statvfs("/lfs", &stat);
	if (!err) {
		return 0;
	}

	return fs_mount(&FS_FSTAB_ENTRY(LFS_FSTAB_NODE));
}

int t2d_storage_init(void)
{
	int err;

	err = ensure_mounted();
	if (err) {
		return err;
	}

	err = ensure_directory("/lfs/ble");
	if (err) {
		return err;
	}

	err = ensure_directory("/lfs/network");
	if (err) {
		return err;
	}

	err = ensure_directory("/lfs/update");
	if (err) {
		return err;
	}

	LOG_INF("LittleFS mounted at /lfs");
	return 0;
}

static int append_line(const char *path, const char *line, size_t len)
{
	struct fs_file_t file;
	int err;

	fs_file_t_init(&file);
	err = fs_open(&file, path, FS_O_CREATE | FS_O_WRITE | FS_O_APPEND);
	if (err) {
		return err;
	}

	err = fs_write(&file, line, len);
	if (err >= 0 && (size_t)err != len) {
		err = -EIO;
	}
	if (err >= 0) {
		err = 0;
	}

	(void)fs_close(&file);
	return err;
}

int t2d_storage_append_advertisement(const char *address, int8_t rssi,
				    const uint8_t *data, size_t data_len)
{
	char record[CONFIG_T2D_BLE_RECORD_BUFFER_SIZE];
	size_t offset;
	int err;

	if (!address || !data) {
		return -EINVAL;
	}

	offset = snprintk(record, sizeof(record), "addr=%s rssi=%d ad=", address, rssi);
	if (offset >= sizeof(record)) {
		return -ENOSPC;
	}

	for (size_t i = 0; i < data_len; ++i) {
		if (offset + 2 >= sizeof(record)) {
			return -ENOSPC;
		}
		offset += snprintk(record + offset, sizeof(record) - offset, "%02x", data[i]);
	}

	if (offset + 1 >= sizeof(record)) {
		return -ENOSPC;
	}
	record[offset++] = '\n';

	k_mutex_lock(&storage_lock, K_FOREVER);
	err = append_line(BLE_LOG_PATH, record, offset);
	k_mutex_unlock(&storage_lock);

	return err;
}

int t2d_storage_save_url(const char *url)
{
	struct fs_file_t file;
	int err;

	if (!url) {
		return -EINVAL;
	}

	k_mutex_lock(&storage_lock, K_FOREVER);
	fs_file_t_init(&file);
	err = fs_open(&file, URL_PATH, FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC);
	if (!err) {
		err = fs_write(&file, url, strlen(url));
		if (err >= 0) {
			err = 0;
		}
		(void)fs_close(&file);
	}
	k_mutex_unlock(&storage_lock);

	return err;
}

int t2d_storage_stage_update(const char *path)
{
	const struct flash_area *slot;
	struct fs_dirent entry;
	struct fs_file_t file;
	uint8_t buffer[UPDATE_COPY_BUFFER_SIZE];
	size_t offset = 0;
	int err;

	if (!path) {
		path = CONFIG_T2D_UPDATE_FILE_PATH;
	}

	err = fs_stat(path, &entry);
	if (err) {
		return err;
	}
	if (entry.type != FS_DIR_ENTRY_FILE) {
		return -EINVAL;
	}

	err = flash_area_open(DT_PARTITION_ID(DT_NODELABEL(slot1_partition)), &slot);
	if (err) {
		return err;
	}
	if (entry.size >= slot->fa_size) {
		flash_area_close(slot);
		return -EFBIG;
	}

	fs_file_t_init(&file);
	err = fs_open(&file, path, FS_O_READ);
	if (err) {
		flash_area_close(slot);
		return err;
	}

	k_mutex_lock(&storage_lock, K_FOREVER);
	err = flash_area_erase(slot, 0, slot->fa_size);
	while (!err) {
		ssize_t read_len = fs_read(&file, buffer, sizeof(buffer));

		if (read_len < 0) {
			err = (int)read_len;
			break;
		}
		if (read_len == 0) {
			break;
		}

		err = flash_area_write(slot, offset, buffer, (size_t)read_len);
		offset += (size_t)read_len;
	}
	k_mutex_unlock(&storage_lock);
	(void)fs_close(&file);
	flash_area_close(slot);
	if (err) {
		return err;
	}

	/* MCUboot validates the signature before it ever boots the candidate. */
	err = boot_request_upgrade(BOOT_UPGRADE_TEST);
	if (!err) {
		LOG_INF("Copied %u bytes to image-1; reboot to test the update", offset);
	}

	return err;
}
