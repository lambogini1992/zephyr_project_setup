/*
 * Kconfig-controlled VCOM routing.
 *
 * Devicetree is generated before the application Kconfig is resolved, so a
 * Kconfig choice cannot safely change zephyr,console or zephyr,shell-uart.
 * UART30 remains the board's early-boot console.  When VCOM1 is selected,
 * this module replaces the serial shell backend with an equivalent UART20
 * backend and redirects printk/stdout after kernel initialization.
 */

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/init.h>
#include <zephyr/shell/shell.h>
#include <zephyr/shell/shell_uart.h>
#include <zephyr/sys/libc-hooks.h>
#include <zephyr/sys/printk-hooks.h>

#if defined(CONFIG_T2D_UART_VCOM1)

static const struct device *const vcom1_uart = DEVICE_DT_GET(DT_NODELABEL(uart20));

static int vcom1_console_out(int c)
{
	if (c == '\n') {
		uart_poll_out(vcom1_uart, '\r');
	}

	uart_poll_out(vcom1_uart, c);
	return c;
}

/*
 * Reuse Zephyr's serial-shell transport implementation. The standard backend
 * is first stopped because it is bound to the board's early VCOM0 chosen node.
 */
SHELL_UART_DEFINE(t2d_vcom1_transport);
SHELL_DEFINE(t2d_vcom1_shell, CONFIG_SHELL_PROMPT_UART, &t2d_vcom1_transport,
	     CONFIG_SHELL_BACKEND_SERIAL_LOG_MESSAGE_QUEUE_SIZE,
	     CONFIG_SHELL_BACKEND_SERIAL_LOG_MESSAGE_QUEUE_TIMEOUT,
	     SHELL_FLAG_OLF_CRLF);

static void vcom0_shell_stopped(const struct shell *shell, int result)
{
	static const struct shell_backend_config_flags cfg_flags =
		SHELL_DEFAULT_BACKEND_CONFIG_FLAGS;
	const bool log_backend = CONFIG_SHELL_BACKEND_SERIAL_LOG_LEVEL > 0;
	const uint32_t log_level =
		(CONFIG_SHELL_BACKEND_SERIAL_LOG_LEVEL > LOG_LEVEL_DBG) ?
		CONFIG_LOG_MAX_LEVEL : CONFIG_SHELL_BACKEND_SERIAL_LOG_LEVEL;

	ARG_UNUSED(shell);

	if (result == 0) {
		(void)shell_init(&t2d_vcom1_shell, vcom1_uart, cfg_flags,
				 log_backend, log_level);
	}
}

static int t2d_vcom1_route_init(void)
{
	if (!device_is_ready(vcom1_uart)) {
		return -ENODEV;
	}

	/* uart_console installs these hooks for VCOM0 during POST_KERNEL. */
	__printk_hook_install(vcom1_console_out);
	__stdout_hook_install(vcom1_console_out);

	/* The standard serial backend is initialized earlier at POST_KERNEL. */
	shell_uninit(shell_backend_uart_get_ptr(), vcom0_shell_stopped);
	return 0;
}

SYS_INIT(t2d_vcom1_route_init, APPLICATION, 0);

#endif /* CONFIG_T2D_UART_VCOM1 */
