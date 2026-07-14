# T2D Tracker nRF54L15

This workspace targets the Tracker-54L schematic with nRF Connect SDK 3.4.0.
The custom board is `t2d_tracker/nrf54l15/cpuapp`.

## Schematic-derived wiring

| Function | Peripheral | SoC pins | Device-tree node |
|---|---|---|---|
| VCOM0, default shell/log console | UART30 | P1.10 TX, P1.11 RX | `uart30` |
| VCOM1, alternate shell/log console | UART20 | P0.00 TX, P0.01 RX | `uart20` |
| MX25R6435F 64-Mbit SPI NOR | SPI00 | P2.06 SCK, P2.08 MISO, P2.09 MOSI, P2.10 nCS | `mx25r6435f` |
| nRF7002 data bus | SPI21 | P2.00 SCK, P2.01 MISO, P2.02 MOSI, P2.05 nCS | `nrf70` |
| nRF7002 host IRQ and buck enable | GPIO | P1.05 IRQ, P1.06 BUCKEN | `nrf70` |
| nRF7002 PTA | GPIO | P1.02 GRANT, P1.03 REQ, P1.04 STATUS, P1.13 SWCTRL1 | `nrf_radio_coex` |

SPI21 is used for nRF7002 because SPI20 shares its hardware instance with
UART20/VCOM1. This keeps both VCOM choices usable.

## Storage and MCUboot

The board divides the 8 MiB external SPI NOR into:

| Region | Offset | Size | Use |
|---|---:|---:|---|
| `image-1` | `0x000000` | `0x15a000` | Raw MCUboot secondary slot |
| `littlefs` | `0x15a000` | `0x6a6000` | `/lfs`: BLE logs, URL history, and downloaded update files |

`image-1` is intentionally a raw partition. MCUboot validates an image from
its own slot format and does not understand LittleFS. The `t2d dfu apply`
command copies a signed image from `/lfs/update/app_update.bin` (or an
explicit path) into `image-1`, requests a test upgrade, and resets. MCUboot
then validates and boots the candidate image; an unconfirmed candidate reverts
on the following reset.

## Build

The project keeps all external dependencies below `dependencies/`:

```text
dependencies/
├── .venv/                 West and all Python build/signing packages
├── .west/                 West workspace metadata
├── sdk-nrf/, zephyr/      nRF Connect SDK v3.4.0 and Zephyr sources
├── modules/, nrfxlib/     West-fetched NCS modules and libraries
├── bootloader/            MCUboot
└── zephyr-sdk-1.0.1/      Zephyr SDK ARM toolchain and host tools
```

The single `scripts/t2d.sh` script supports Ubuntu (including Ubuntu under
WSL) and macOS. It requires Python 3 with `venv` support, Git, and CMake on
`PATH`. It installs West, fetches the pinned NCS v3.4.0 manifest, installs
Python build packages, and uses Zephyr's installer to download the SDK version
pinned by that NCS release (currently 1.0.1). Only the `arm-zephyr-eabi`
compiler and the required Zephyr host tools are installed.

Install the required host tools before continuing:

| Platform | Prerequisites |
|---|---|
| Ubuntu | `sudo apt install python3 python3-venv git cmake` |
| macOS | Install Python 3, Git, and CMake, for example: `brew install python git cmake` |
| Windows | Use Ubuntu in WSL and install the Ubuntu prerequisites above. |

### Ubuntu, WSL, and macOS

```sh
./scripts/t2d.sh setup
source scripts/t2d.sh
cd dependencies
west build -s ../main -b t2d_tracker/nrf54l15/cpuapp -d ../build/t2d_tracker \
  -- -DBOARD_ROOT=..
```

Run the script with `setup` (or without an argument) to install or update the
dependencies. Source the same script to activate West and the Zephyr SDK in
the current shell. It creates `dependencies/.west/config`, which points to the
root `west.yml`. Run West commands from `dependencies/`; do not run
`west init -l .`. The `dependencies/` contents are generated and ignored by
Git on every supported host.

To switch logs and the shell to VCOM1:

```sh
west build -s ../main -b t2d_tracker/nrf54l15/cpuapp -d ../build/t2d_vcom1 \
  -- -DBOARD_ROOT=.. -DEXTRA_CONF_FILE=../main/overlay-vcom1.conf
```

The default is `CONFIG_T2D_UART_VCOM0=y`.

VCOM0 remains available for the earliest boot output because devicetree is
generated before Kconfig. Once the kernel starts, selecting
`CONFIG_T2D_UART_VCOM1=y` moves the shell, `printk`, and stdout to VCOM1.

## Hardware connection and serial console

Power the Tracker using its designed board power input. The nRF54L15 I/O rail
is 1.8 V: do not drive a 3.3 V or 5 V USB-to-UART adapter directly into the
VCOM signals.

Connect a **1.8 V logic-level** USB-to-UART adapter as follows. Do not use the
adapter's VCC pin to power the board; connect ground only.

| USB-to-UART adapter | Tracker signal | nRF54L15 pin | Default use |
|---|---|---|---|
| GND | GND | — | Required common reference |
| RXD | VCOM0 TX | P1.10 | Receive shell/log output |
| TXD | VCOM0 RX | P1.11 | Send shell commands |

Open the serial terminal at **115200 baud, 8 data bits, no parity, 1 stop bit,
no flow control**. VCOM0 is the default console. A build made with
`overlay-vcom1.conf` uses VCOM1 after boot; wire it crossed in the same way
(adapter RXD to P0.00 / VCOM1 TX, adapter TXD to P0.01 / VCOM1 RX).

For SWD programming and recovery, connect a J-Link or compatible debugger to
the nRF54L15 test points from the schematic:

| Debugger signal | Tracker test point | nRF54L15 pin |
|---|---|---|
| SWDIO | TP3 | P0.25 |
| SWCLK | TP2 | P0.26 |
| nRESET | TP10 | P0.30 |
| GND | GND | — |
| VTref (sense only) | 1V8 | — |

The debugger must use the target's 1.8 V reference. It must not source a
higher voltage onto the SWD or UART lines.

## Connect to a Wi-Fi STA

The nRF7002 operates as a station. After opening the VCOM0 shell, scan for
access points and save a WPA2-Personal credential:

```text
wifi scan
wifi cred add -s "YOUR_SSID" -p "YOUR_PASSWORD" -k 1
wifi cred list
wifi cred auto_connect
```

`-k 1` selects WPA2-PSK. Add `-b 2` or `-b 5` when the AP must be restricted
to 2.4 GHz or 5 GHz, respectively. Credentials are stored in internal
settings and the application automatically attempts to connect to a stored
network after every boot. `wifi cred auto_connect` is needed immediately after
adding a credential; `wifi disconnect` disconnects the station.

Wait for the shell's connection result and DHCP messages, then verify the
link and use the application command:

```text
net iface
t2d net http://example.com/
```

The `t2d net` URI scheme must match the selected build configuration:

| Kconfig selection | Example |
|---|---|
| `CONFIG_T2D_NETWORK_PROTOCOL_HTTP=y` | `t2d net http://example.com/` |
| `CONFIG_T2D_NETWORK_PROTOCOL_HTTPS=y` | `t2d net https://example.com/` |
| `CONFIG_T2D_NETWORK_PROTOCOL_MQTT=y` | `t2d net mqtt://broker.example:1883/t2d/topic` |

HTTPS needs the endpoint CA certificate provisioned under
`CONFIG_T2D_TLS_SEC_TAG`. Use `wifi help` or `wifi cred add --help` on the
device for the complete Wi-Fi-shell syntax, including WPA3 and enterprise
networks.

## Program the initial image or recover over SWD

Build the MCUboot-enabled image as shown above. The two images required for a
new board are:

| Image | File | Purpose |
|---|---|---|
| MCUboot | `build/t2d_tracker/mcuboot/zephyr/zephyr.hex` | Bootloader in internal RRAM |
| Application | `build/t2d_tracker/main/zephyr/zephyr.signed.hex` | Signed primary image (`image-0`) |

Use the signed application image. An unsigned `zephyr.hex` is not accepted by
the installed MCUboot bootloader. This custom board currently has no
`board.cmake` runner definition, so `west flash` is intentionally unavailable;
program it with J-Link directly:

```text
JLinkExe -device nRF54L15_M33 -if SWD -speed 4000 -autoconnect 1
connect
loadfile build/t2d_tracker/mcuboot/zephyr/zephyr.hex
loadfile build/t2d_tracker/main/zephyr/zephyr.signed.hex
r
g
exit
```

Run this from the project root. The two `loadfile` commands program distinct
internal-RRAM partitions, so both are needed for a first installation or a
bootloader recovery. Do not use the J-Link `erase` command unless intentionally
resetting the device's internal nonvolatile state.

## Update the application with the installed MCUboot bootloader

For normal updates, leave MCUboot in place. Build the new application and use
the signed binary as the input to the update process:

```sh
cd dependencies
west build -s ../main -b t2d_tracker/nrf54l15/cpuapp -d ../build/update --pristine \
  -- -DBOARD_ROOT=..
# Update payload: ../build/update/main/zephyr/zephyr.signed.bin
```

Copy `zephyr.signed.bin` to the LittleFS path
`/lfs/update/app_update.bin`, then issue the UART-shell command:

```text
t2d dfu apply
```

The command erases the raw external `image-1` slot, copies the signed file
from LittleFS into that slot, requests an MCUboot **test** upgrade, and resets.
MCUboot verifies the signature before starting it. If the candidate image is
not confirmed, the next reset rolls back to the previous application.

> **Current implementation limitation:** the application does not yet call
> `boot_write_img_confirmed()` after a successful test boot. Consequently, a
> staged image can be evaluated for one boot but rolls back on the next reset.
> Add an application-health check followed by `boot_write_img_confirmed()` to
> make a field update permanent.

`dfu_application.zip` is a packaging artifact; `t2d dfu apply` expects the
uncompressed `zephyr.signed.bin`, not the ZIP file. The current application
implements staging and activation only: its `t2d net` command is a network
demonstration and does **not** download a firmware file into LittleFS, and no
UART file-transfer service is enabled. A production update path must therefore
add a delivery mechanism (for example an HTTP download-to-LittleFS service or
MCUmgr/SMP) before running `t2d dfu apply`. Until then, use the SWD procedure
above for application replacement.

## UART-shell demo

The application starts a BLE central scan by default. It prints each received
advertisement with RSSI and appends the complete advertising payload as hex to
`/lfs/ble/scan.log`.

Use the STA setup procedure above, then use the T2D command group:

```text
t2d scan stop
t2d scan start
t2d net http://example.com/
t2d dfu apply
```

`CONFIG_T2D_NETWORK_PROTOCOL_HTTP` is the default. Select
`CONFIG_T2D_NETWORK_PROTOCOL_HTTPS` or `CONFIG_T2D_NETWORK_PROTOCOL_MQTT` to
build the same UART URL command for those transports. HTTPS requires a trusted
CA certificate provisioned under `CONFIG_T2D_TLS_SEC_TAG`; MQTT URLs use the
form `mqtt://broker:1883/topic` and publish the supplied URI as the payload.
