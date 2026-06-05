# radio_hal

Generic Radio HAL for wireless radios (Wi-Fi, Modem, BT, 15.4).

Radio HAL provides a shared API to the application layer and abstracts:

- Standard driver interfaces: NL80211, wpa_supplicant, D-Bus, serial/AT, modem QMI
- Non-standard interfaces: sysfs, debugfs, relayfs, vendor IOCTL

## Architecture

![radio_hal architecture](docs/architecture.svg)

### Layers

| Layer | Components | Role |
|-------|------------|------|
| **Application** | `radio_manager`, `radio_hal_daemon` | Load YAML config, start radio event threads, run CLI tests |
| **Common** | `libradio_hal.so` | Factory attach/detach, YAML parsing, IPC, shared `radio_generic_func` vtable |
| **HAL** | Wi-Fi HAL, Modem HAL | Per-radio state machines, driver-specific logic |
| **Platform** | NL80211, wpa_supplicant, debugfs, AT, qmicli | Linux kernel and userspace interfaces (vendored C for wpa_ctrl and AT channel) |

### Design

**Attach and dispatch.** `radio_hal_attach()` selects the HAL implementation by radio type (`RADIO_WIFI`, `RADIO_MODEM`, etc.) and returns a `radio_context` with a function-pointer table (`radio_generic_func`) for all radio operations.

**Configuration.** YAML files describe per-radio settings. Wi-Fi accepts multiple space-separated YAML files (one per radio index). See `wifi_example_0.yaml` and `modem_example.yaml`.

**Event model.** `radio_manager` opens each radio, then spawns a pthread per radio that blocks in `radio_event_loop()`:

- **Wi-Fi** — reads wpa_supplicant monitor events, drives a table-based state machine (INIT → IF_UP → CONNECTED)
- **Modem** — reads from an internal pipe fed by the AT channel unsolicited handler

**Multi-radio Wi-Fi.** Up to two Wi-Fi radios (`WIFI_RADIO_MAX`) with independent state per index.

**Shared library.** All HAL code is built into `libradio_hal.so`. Binaries link against it.

**BT / 15.4.** Attach stubs exist; implementation is not yet complete.

## Dependencies

On Debian/Ubuntu:

```bash
sudo apt install libnl-genl-3-dev libyaml-dev
```

For modem testing:

```bash
sudo apt install libqmi-utils
```

Optional tools used by integration test scripts: `batctl`, `alfred`, `batadv-vis`, `udhcpc`, `iw`.

## Build

Clone the repository:

```bash
git clone https://github.com/tiiuae/radio_hal
cd radio_hal
```

Production build (daemon `radio_manager`):

```bash
make
```

Unit-test build (daemon `radio_hal_daemon` with direct CLI API calls):

```bash
make RADIO_HAL_UNIT_TEST=1
```

Clean and rebuild:

```bash
make clean
make
# or
make rebuild
```

Cross-compile: set `TARGET_DIR` to the sysroot so libnl headers resolve (`-I$(TARGET_DIR)/usr/include/libnl3/`).

## Install

```bash
sudo make install
sudo make install RADIO_HAL_UNIT_TEST=1   # installs radio_hal_daemon
```

Installs to `$(INSTALL_ROOT)/usr/bin/` and `$(INSTALL_ROOT)/usr/lib/`.

## Run

### radio_manager (YAML-driven)

```bash
./radio_manager -w wifi_example_0.yaml
./radio_manager -w "wifi_example_0.yaml wifi_example_1.yaml"   # two radios
./radio_manager -m modem_example.yaml
./radio_manager -h
```

Options:

| Flag | Description |
|------|-------------|
| `-w` | Wi-Fi YAML config (space-separated for multiple radios) |
| `-m` | Modem YAML config |
| `-b` | Bluetooth YAML config (stub) |
| `-z` | 15.4 / Zigbee YAML config (stub) |

### radio_hal_daemon (unit-test CLI)

Built with `RADIO_HAL_UNIT_TEST=1`. Invokes HAL APIs directly, e.g.:

```bash
radio_hal_daemon -w 0 radio_mesh_join <ssid> <psk> <freq>
radio_hal_daemon -w 0 radio_hal_connect_ap <ssid> <psk>
radio_hal_daemon -m 0 radio_hal_get_rssi <apn> <pin> <at_serial>
```

## Configuration

**Wi-Fi** (`wifi_example_0.yaml`): SSID, encryption, country, frequency, bandwidth, mode (`mesh` / `ap` / `sta`), mesh forwarding, tx power.

**Modem** (`modem_example.yaml`): APN, SIM PIN, AT serial port (e.g. `/dev/ttyUSB2`).

## Testing

Requires root and real hardware (Wi-Fi card, modem). Install the desired binary first.

**HAL API tests** (`test/test_radio_hal.sh`):

```bash
sudo ./test/test_radio_hal.sh mesh <ssid> <psk> <ip> <mask> <freq>
sudo ./test/test_radio_hal.sh ap   <ssid> <psk> <ip> <mask> <freq>
sudo ./test/test_radio_hal.sh sta  <ssid> <psk> <ip> <mask> <freq>
sudo ./test/test_radio_hal.sh modem <apn> <pin> <at_serial>
sudo ./test/test_radio_hal.sh off
```

**Manager tests** (`test/test_radio_manager.sh`): start `radio_manager` in a separate shell, then run the script.

```bash
# terminal 1
radio_manager -w wifi_example_0.yaml

# terminal 2
sudo ./test/test_radio_manager.sh wifi_example_0.yaml <ip> <mask>
```

For modem on Ubuntu, disable ModemManager if it conflicts:

```bash
sudo systemctl stop ModemManager.service
```

## Project layout

```
inc/                  Public headers (radio_hal.h, radio_hal_yaml.h, debug.h)
src/common/           Attach factory, YAML parser, IPC, manager/daemon mains
src/wifi/             Wi-Fi HAL, stats, wpa_supplicant socket (C)
src/modem/            Modem HAL, AT channel (C)
docs/                 Architecture diagram
test/                 Integration test scripts
wifi_example_*.yaml   Wi-Fi configuration examples
modem_example.yaml    Modem configuration example
```
