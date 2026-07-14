#include <errno.h>

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/reboot.h>

#include "t2d_ble_scan.h"
#include "t2d_network.h"
#include "t2d_storage.h"

static int cmd_scan_start(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(shell);
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	return t2d_ble_scan_start();
}

static int cmd_scan_stop(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(shell);
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	return t2d_ble_scan_stop();
}

static int cmd_network_url(const struct shell *shell, size_t argc, char **argv)
{
	int err;

	ARG_UNUSED(argc);
	err = t2d_network_send_url(argv[1]);
	if (err) {
		shell_error(shell, "URL operation failed: %d", err);
		return err;
	}

	shell_print(shell, "URL command completed");
	return 0;
}

static int cmd_dfu_apply(const struct shell *shell, size_t argc, char **argv)
{
	const char *path = (argc == 2) ? argv[1] : NULL;
	int err;

	err = t2d_storage_stage_update(path);
	if (err) {
		shell_error(shell, "DFU staging failed: %d", err);
		return err;
	}

	shell_print(shell, "MCUboot test update requested; rebooting");
	k_sleep(K_MSEC(50));
	sys_reboot(SYS_REBOOT_COLD);
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(t2d_scan_cmds,
	SHELL_CMD_ARG(start, NULL, "Start BLE central scan", cmd_scan_start, 1, 0),
	SHELL_CMD_ARG(stop, NULL, "Stop BLE central scan", cmd_scan_stop, 1, 0),
	SHELL_SUBCMD_SET_END
);

SHELL_STATIC_SUBCMD_SET_CREATE(t2d_dfu_cmds,
	SHELL_CMD_ARG(apply, NULL,
		      "Copy signed image from LittleFS to image-1 and reboot [path]",
		      cmd_dfu_apply, 1, 1),
	SHELL_SUBCMD_SET_END
);

SHELL_STATIC_SUBCMD_SET_CREATE(t2d_cmds,
	SHELL_CMD_ARG(scan, &t2d_scan_cmds, "BLE scan controls", NULL, 1, 0),
	SHELL_CMD_ARG(net, NULL, "Send selected protocol URL: net <URI>", cmd_network_url, 2, 0),
	SHELL_CMD_ARG(dfu, &t2d_dfu_cmds, "MCUboot update controls", NULL, 1, 0),
	SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(t2d, &t2d_cmds, "T2D Tracker commands", NULL);
