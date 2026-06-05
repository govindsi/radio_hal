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
