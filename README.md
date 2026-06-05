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

## Install & Clone


## Clone repositories:

```

$ git clone https://github.com/tiiuae/radio_hal

$ cd radio_hal


```
## Install netlink library
```

$ sudo apt install libnl-genl-3-dev

```
## Install yaml library
```

$ sudo apt install libyaml-dev

```
## Install libqmi-utils for modem (qmicli)
```

$ sudo apt-get install libqmi-utils

```
## Build Modules
```

$ make

```

## Install Modules
```

$ sudo make install

```

## Build and install for unit testing
```
$ make RADIO_HAL_UNIT_TEST=1
$ sudo make install RADIO_HAL_UNIT_TEST=1
```
