#ifndef WIFI_HAL_PRIVATE_H
#define WIFI_HAL_PRIVATE_H

#include "radio_hal.h"
#include "radio_hal_yaml.h"
#include "wifi_hal.h"

#define WIFI_RADIO_HAL_MAJOR_VERSION 1
#define WIFI_RADIO_HAL_MINOR_VERSION 0

#define CMD_BUFFER_SIZE (sizeof(char) * 2048)
#define MAC_ADDRESS_LENGTH (sizeof(char) * 18)
#define RESP_BUFFER_SIZE (sizeof(char) * 2048)
#define SOCKET_PATH_LENGTH (sizeof(char) * 64)

void replace_line_change(char *buf, size_t size);

int wifi_hal_run_sys_cmd(radio_context *ctx, char *cmd, char *resp_buf, int resp_size);

int wifi_hal_nl80211_attach(wifi_softc *sc);
void wifi_hal_nl80211_dettach(wifi_softc *sc);
int wifi_hal_register_nl_cb(wifi_softc *sc);
int wifi_hal_get_interface(netlink_ctx *nl_ctx);
int wifi_hal_get_stainfo(netlink_ctx *nl_ctx, int index);
int wifi_hal_set_txpower(netlink_ctx *nl_ctx, int index, wifi_config *config);
int wifi_hal_set_distance(netlink_ctx *nl_ctx, int index, wifi_config *config);
int wifi_hal_set_country(netlink_ctx *nl_ctx, int index, wifi_config *config);
int wifi_hal_set_mesh_fwding(netlink_ctx *nl_ctx, int index, wifi_config *config);
void wifi_hal_read_iface_mac(wifi_softc *sc, char *mac_addr, int index);

int wifi_hal_open(radio_context *ctx, radio_type type);
int wifi_hal_close(radio_context *ctx, radio_type type);
int wifi_hal_get_mac_addr(radio_context *ctx, char *mac_addr, int radio_index);

int wifi_hal_get_scan_results(radio_context *ctx, char *results, int index);
int wifi_hal_connect_ap(radio_context *ctx, int index);
int wifi_hal_create_ap(radio_context *ctx, int index);
int wifi_hal_join_mesh(radio_context *ctx, int index);

void wifi_events(radio_context *ctx);

#endif
