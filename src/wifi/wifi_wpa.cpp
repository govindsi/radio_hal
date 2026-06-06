#include <unistd.h>
#include <cstdint>
#include <cstdarg>
#include <cerrno>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <poll.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include "debug.h"
#include "radio_hal.h"
#include "iradio_hal.hpp"
#include "platform/platform_services.hpp"
#include "radio_hal_yaml.h"
#include "state_machine.hpp"
#include "wifi_hal.h"
#include "wifi_hal_private.h"
#include "wpa_socket/wpa_ctrl.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"

static const char *client_socket_dir[WIFI_RADIO_MAX] = {nullptr};

const char *wifi_wpa_ctrl_dir(const wifi_softc *sc)
{
	if (sc && sc->platform_svc)
		return sc->platform_svc->config.wpa_ctrl_dir;
	return "/var/run/wpa_supplicant/";
}

const platform::Config &wifi_platform_config(const wifi_softc *sc)
{
	static const platform::Config default_config;
	if (sc && sc->platform_svc)
		return sc->platform_svc->config;
	return default_config;
}

void replace_line_change(char *buf, size_t size) {
	int len;

	len = strnlen(buf, size);
	if (len > 0 && (buf[len-1] == '\n'|| buf[len-1] == '\0') ) {
		buf[len-1] = '\0';
	}
}

int wifi_hal_run_sys_cmd(struct radio_context *ctx, char *cmd, char *resp_buf, int resp_size)
{
	platform::IShellCommand *shell = nullptr;
	if (ctx && ctx->platform)
		shell = ctx->platform->shell.get();
	if (!shell)
		return -1;
	return shell->run(cmd, resp_buf, resp_size);
}
int wifi_hal_wpa_mesh_attach(struct wifi_softc *sc, int index)
{
	struct wpa_ctrl_ctx *ctx = &sc->wpa_ctx[index];
	char sock_path[SOCKET_PATH_LENGTH] = {0};
	int len = 0;

	len += snprintf(sock_path, SOCKET_PATH_LENGTH, "%s", wifi_wpa_ctrl_dir(sc));
	snprintf(sock_path + len, SOCKET_PATH_LENGTH - len, "%s",
		 (const char *)(sc->nl_ctx.ifname[index]));

	ctx->mesh_ctrl = wpa_ctrl_open2(sock_path, client_socket_dir[index]);
	if (!ctx->mesh_ctrl) {
		hal_err(HAL_DBG_WIFI, "Couldn't open '%s'\n", sock_path);
		return -1;
	}

	return 0;
}

int wifi_hal_wpa_attach(struct wifi_softc *sc, int index)
{
	struct wpa_ctrl_ctx *ctx = &sc->wpa_ctx[index];
	char sock_path[SOCKET_PATH_LENGTH] = {0};
	int len = 0;

	/* Initialise even not used */
	ctx->mesh_ctrl = (wpa_ctrl *) nullptr;

	len += snprintf(sock_path, SOCKET_PATH_LENGTH, "%s", wifi_wpa_ctrl_dir(sc));
	len += snprintf(sock_path + len, SOCKET_PATH_LENGTH - len, "%s",
			(const char *)(sc->nl_ctx.ifname[index]));
	ctx->ctrl = wpa_ctrl_open2(sock_path, client_socket_dir[index]);
	if (!ctx->ctrl) {
		hal_err(HAL_DBG_WIFI, "Couldn't open '%s'\n", sock_path);
		return -1;
	}
	ctx->fd = wpa_ctrl_get_fd(ctx->ctrl);

	ctx->monitor = wpa_ctrl_open2(sock_path, client_socket_dir[index]);
	if (!ctx->monitor) {
		hal_err(HAL_DBG_WIFI, "Couldn't open '%s'\n", sock_path);
		wpa_ctrl_close(ctx->ctrl);
		return -1;
	}

	if (wpa_ctrl_attach(ctx->monitor) < 0) {
		hal_err(HAL_DBG_WIFI, "wpa_ctrl monitor attach failed");
		wpa_ctrl_close(ctx->monitor);
		wpa_ctrl_close(ctx->ctrl);
		return -1;
	}

	return 0;
}

void wifi_hal_wpa_dettach(struct wifi_softc *sc, int index)
{
	struct wpa_ctrl_ctx *ctx = &sc->wpa_ctx[index];

	wpa_ctrl_close(ctx->monitor);
	wpa_ctrl_close(ctx->ctrl);
	wpa_ctrl_close(ctx->mesh_ctrl);
}

int create_default_wpa_config(const platform::Config &config)
{
	FILE *fd;

	fd = fopen(config.wpa_conf_path, "w");
	if (!fd) {
		return -ENOMEM;
	}

	fprintf(fd, "ctrl_interface=DIR=%s\n", config.wpa_ctrl_interface_dir);
	fclose(fd);

	return 0;
}

int wifi_hal_start_wpa_dummy_config(struct radio_context *ctx, int radio_index)
{
	char *cmd_buf = nullptr;
	char resp_buf[RESP_BUFFER_SIZE] = {0};
	int ret = 0;
	int str_len = 0;
	int len = sizeof(resp_buf) - 1;

	struct wifi_softc *sc = radio_wifi_softc(ctx);
	const platform::Config &config = wifi_platform_config(sc);

	ret = create_default_wpa_config(config);
	if (ret) {
		hal_err(HAL_DBG_WIFI, "failed to create default wpa configuration\n");
		return -1;
	}

#if 0
	asprintf(&cmd_buf, (const char*) "iw dev %s del 2>/dev/null", MESH_NAME);
	ret = wifi_hal_run_sys_cmd(ctx, cmd_buf, resp_buf, len);
	if (ret) {
		hal_warn(HAL_DBG_WIFI, "failed to delete stale mesh interface\n");
	}
	safe_free(cmd_buf);
#endif

	for (int i=0; i < sc->radio_amount; i++) {

		str_len = asprintf(&cmd_buf, (const char*) "rm %s%s 2>/dev/null",
				   config.wpa_ctrl_dir, sc->nl_ctx.ifname[i]);
		if (str_len)
			ret = wifi_hal_run_sys_cmd(ctx, cmd_buf, resp_buf, len);
		else
			return -1;

		if (ret) {
			hal_warn(HAL_DBG_WIFI, "failed to delete default ctrl interface\n");
		}
		free(cmd_buf);

		str_len = asprintf(&cmd_buf,
						(const char*) "wpa_supplicant -dd -Dnl80211 -B -i%s -c%s -f %s ",
						 sc->nl_ctx.ifname[i], config.wpa_conf_path,
						 config.wpa_log_path);
		if (str_len)
			ret = wifi_hal_run_sys_cmd(ctx, cmd_buf, resp_buf, len);
		else
			return -1;

		if (ret) {
			hal_err(HAL_DBG_WIFI, "failed to start supplicant with default conf\n");
			return -1;
		}
		free(cmd_buf);
	}
	return ret;
}

int wifi_hal_open(struct radio_context *ctx, enum radio_type type)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);
	int err = 0;

	sc->radio_amount = 0;

	err = wifi_hal_get_interface(&sc->nl_ctx);
	if (err<0) {
		hal_err(HAL_DBG_WIFI, "no wifi device");
		return -1;
	}

	for (int i = 0; i < sc->radio_amount; i++) {
		hal_info(HAL_DBG_WIFI, "wifi(%d) interface: %s, phy%s , interface index = %d\n", i, sc->nl_ctx.ifname[i], sc->nl_ctx.phyname[i], sc->nl_ctx.ifindex[i]);
	}

	err = wifi_hal_start_wpa_dummy_config(ctx, type);
	if (err) {
		hal_info(HAL_DBG_WIFI, "wifi hal default supplicant start failed\n");
	}

	for (int i = 0; i < sc->radio_amount; i++) {
		err = wifi_hal_wpa_attach(sc, i);
		if (err) {
			hal_err(HAL_DBG_WIFI, "wpa_attach failed \n");
			return err;
		}
	}

	return 0;
}

int wifi_hal_close(struct radio_context *ctx, enum radio_type type) {
	struct wifi_softc *sc = radio_wifi_softc(ctx);

	for (int i = 0; i < sc->radio_amount; i++) {
		wifi_hal_wpa_dettach(sc, i);
		memset(sc->nl_ctx.ifname[i], 0, RADIO_IFNAME_SIZE);
		sc->nl_ctx.ifindex[i] = -1;
	}

	return 0;
}

int wifi_hal_get_mac_addr(struct radio_context *ctx, char *mac_addr, int radio_index)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);

	wifi_hal_read_iface_mac(sc, mac_addr, radio_index);
	return 0;
}

int wifi_hal_send_wpa_command(struct wpa_ctrl_ctx *ctx, int index, const char *cmd, char *resp, size_t *resp_size)
{
	int ret;

	if (!ctx[index].monitor) {
		hal_err(HAL_DBG_WIFI, "ctrl socket not connected and cmd dropped:%s\n", cmd);
		return -1;
	}

	if (cmd)
		ret = wpa_ctrl_request(ctx[index].ctrl, cmd, strlen(cmd), resp, resp_size, nullptr);
	else {
		hal_err(HAL_DBG_WIFI, "nullptr error");
		return -1;
	}

	if (ret == -2) {
		hal_err(HAL_DBG_WIFI, "'%s' command timed out.\n", cmd);
		return -2;
	} else if (ret < 0 || strncmp(resp, "FAIL", 4) == 0) {
		return -1;
	}

	if (DEBUG) {
		replace_line_change(resp, (size_t)*resp_size);
		hal_debug(HAL_DBG_WIFI, "%s:%s\n", cmd, resp);
	}

	return 0;
}

int wifi_hal_send_wpa_mesh_command(struct wpa_ctrl_ctx *ctx, int index, const char *cmd, char *resp, size_t *resp_size)
{
	int ret;

	if (cmd) {
		if (!ctx[index].mesh_ctrl) {
			hal_err(HAL_DBG_WIFI, "mesh ctrl socket not connected and cmd dropped:%s\n", cmd);
			return -1;
		}
		ret = wpa_ctrl_request(ctx[index].mesh_ctrl, cmd, strlen(cmd), resp, (size_t *) resp_size, nullptr);
	} else {
		hal_err(HAL_DBG_WIFI, "nullptr error");
		return -1;
	}

	if (ret == -2) {
		hal_err(HAL_DBG_WIFI, "'%s' command timed out.\n", cmd);
		return -2;
	} else if (ret < 0 || strncmp(resp, "FAIL", 4) == 0) {
		return -1;
	}

	if (DEBUG) {
		replace_line_change(resp, (size_t)*resp_size);
		hal_debug(HAL_DBG_WIFI, "%s:%s\n", cmd, resp);
	}

	return 0;
}

int wifi_hal_trigger_scan(struct wifi_softc *sc, int index)
{
	char buf[CMD_BUFFER_SIZE];
	size_t len = 0;

	len = sizeof(buf) - 1;
	wifi_hal_send_wpa_command(sc->wpa_ctx, index, "SCAN", buf, &len);
	if (len)
		hal_info(HAL_DBG_WIFI, "SCAN TRIGGER:%s\n", buf);

	return 0;
}

int wifi_hal_get_scan_results(struct radio_context *ctx, char *results, int index)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);
	char buf[4096];
	size_t len = 0;

	len = sizeof(buf) - 1;
	wifi_hal_trigger_scan(sc, index);
	wifi_hal_send_wpa_command(sc->wpa_ctx, index, "SCAN_RESULTS", buf, &len);
	if (len && DEBUG)
		hal_info(HAL_DBG_WIFI, "SCAN RESULTS:%s\n", buf);

	memcpy(results, buf, len);

	return 0;
}

int wifi_hal_connect_ap(struct radio_context *ctx, int index)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);
	struct wifi_config *config = radio_wifi_config(ctx, index);
	struct netlink_ctx *nl_ctx = &sc->nl_ctx;
	char *cmd_buf = nullptr;
	char resp_buf[RESP_BUFFER_SIZE] = {0};
	char nw_id[6] = {0};
	size_t len = sizeof(resp_buf) - 1;
	int ret = 0;
	int str_len = 0;

	str_len = asprintf(&cmd_buf, (const char*) "REMOVE_NETWORK all");
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret < 0) {
		hal_err(HAL_DBG_WIFI, "Fail to remove existing NW\n");
		return ret;
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "ADD_NETWORK");
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret < 0) {
        hal_err(HAL_DBG_WIFI, "Fail to add NW\n");
        return ret;
	} else {
		if (strlen(resp_buf) < sizeof(nw_id) - 1) {
			strncpy(nw_id, resp_buf, sizeof(nw_id));
			replace_line_change(nw_id, sizeof(nw_id));
			hal_info(HAL_DBG_WIFI, "NWID %s\n", nw_id);
		}
	}
	free(cmd_buf);

	// set bandwidth
	ret = wifi_debugfs_write(sc, "chanbw", config->bw, index);
	if (ret)
		hal_warn(HAL_DBG_WIFI, "failed to set bandwidth, card not supporting?\n");

	ret = wifi_hal_set_txpower(nl_ctx, index, config);
	if (ret<0)
		hal_warn(HAL_DBG_WIFI, "failed to set tx_power, card not supporting?\n");

	ret = wifi_hal_set_distance(nl_ctx, index, config);
	if (ret<0)
		hal_warn(HAL_DBG_WIFI, "failed to set distance, card not supporting?\n");

	ret = wifi_hal_set_country(nl_ctx, index, config);
	if (ret<0)
		hal_warn(HAL_DBG_WIFI, "failed to set country, card not supporting?\n");

	str_len = asprintf(&cmd_buf, (const char*) "%s%s%s\"%s\"", "SET_NETWORK ", nw_id, " ssid ", config->ssid);
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "Fail to set ssid\n");
		return ret;
	} else {
		free(cmd_buf);

		str_len = asprintf(&cmd_buf, (const char*) "%s%s%s\"%s\"", "SET_NETWORK ", nw_id, " psk ", config->key);
		if (str_len)
			wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
		else
			return -1;

		if (strncmp(resp_buf, "OK", 2) == 0) {
			str_len = asprintf(&cmd_buf, (const char*) "%s%s", "ENABLE_NETWORK ", nw_id);
			if (str_len)
				wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
			else
				return -1;
		} else {
			hal_err(HAL_DBG_WIFI, "failed to enable network\n");
			return -1;
		}
	}
	free(cmd_buf);

	return 0;
}

int wifi_hal_create_ap(struct radio_context *ctx, int index)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);
	struct wifi_config *config = radio_wifi_config(ctx, index);
	struct netlink_ctx *nl_ctx = &sc->nl_ctx;
	char *cmd_buf = nullptr;
	char resp_buf[RESP_BUFFER_SIZE] = {0};
	char nw_id[6] = {0};
	size_t len = sizeof(resp_buf) - 1;
	int ret = 0;
	int str_len = 0;


	str_len = asprintf(&cmd_buf, (const char*) "REMOVE_NETWORK all");
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret < 0) {
		hal_err(HAL_DBG_WIFI, "Fail to remove existing NW\n");
		return ret;
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "ADD_NETWORK");
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret < 0) {
		hal_err(HAL_DBG_WIFI, "Fail to add NW\n");
		return ret;
	} else {
		if (strlen(resp_buf) < sizeof(nw_id) - 1) {
			strncpy(nw_id, resp_buf, sizeof(nw_id));
			replace_line_change(nw_id, sizeof(nw_id));
			hal_info(HAL_DBG_WIFI, "NWID %s\n", nw_id);
		}
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "SET_NETWORK %s mode 2", nw_id);
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to set ap mode\n");
		return -1;
	}
	free(cmd_buf);

	// set bandwidth
	ret = wifi_debugfs_write(sc, "chanbw", config->bw, index);
	if (ret)
		hal_warn(HAL_DBG_WIFI, "failed to set bandwidth, card not supporting?\n");

	ret = wifi_hal_set_txpower(nl_ctx, index, config);
	if (ret<0)
		hal_warn(HAL_DBG_WIFI, "failed to set tx_power, card not supporting?\n");

	ret = wifi_hal_set_distance(nl_ctx, index, config);
	if (ret<0)
		hal_warn(HAL_DBG_WIFI, "failed to set distance, card not supporting?\n");

	ret = wifi_hal_set_country(nl_ctx, index, config);
	if (ret<0)
		hal_warn(HAL_DBG_WIFI, "failed to set country, card not supporting?\n");

	str_len = asprintf(&cmd_buf, (const char*) "SET_NETWORK %s ssid \"%s\"", nw_id, config->ssid);
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to set mesh ssid\n");
		return -1;
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "SET_NETWORK %s frequency %s", nw_id, config->freq);
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to set mesh freq\n");
		return -1;
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "SET_NETWORK %s key_mgmt WPA-PSK", nw_id);
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to set mesh key mgmt\n");
		return -1;
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "SET_NETWORK %s psk \"%s\"", nw_id, config->key);
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to set mesh psk\n");
		return -1;
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "ENABLE_NETWORK %s", nw_id);
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
			hal_err(HAL_DBG_WIFI, "failed to enable network\n");
		return -1;
	}
	free(cmd_buf);

	return 0;
}

int wifi_hal_join_mesh(struct radio_context *ctx, int index)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);
	struct netlink_ctx *nl_ctx = &sc->nl_ctx;
	struct wifi_config *config = radio_wifi_config(ctx, index);
	char *cmd_buf = nullptr;
	char resp_buf[RESP_BUFFER_SIZE] = {0};
	char nw_id[6] = {0};
	size_t len = sizeof(resp_buf) - 1;
	int ret = 0;
	int str_len = 0;

    hal_info(HAL_DBG_WIFI, "wifi_hal_join_mesh\n");

	/* To do: Back up  AP config and Add support for SAP + MESH later */
    ret = wifi_hal_wpa_mesh_attach(sc, index);
	if (ret) {
		hal_err(HAL_DBG_WIFI, "wpa_supplicant mesh attach failed\n");
		return -1;
	}

	str_len = asprintf(&cmd_buf, (const char*) "REMOVE_NETWORK all");
	if (str_len)
		ret = wifi_hal_send_wpa_command(sc->wpa_ctx, index, cmd_buf, resp_buf, (size_t *)&len);
	else
		return -1;

	if (ret < 0) {
		/* To Do: remove this once concurrency supported */
		hal_warn(HAL_DBG_WIFI, "Fail to remove existing NW\n");
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "ADD_NETWORK");
	if (str_len)
		ret = wifi_hal_send_wpa_mesh_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret < 0) {
		hal_err(HAL_DBG_WIFI, "mesh add network failed\n");
		return -1;
	} else {
		if (strlen(resp_buf) < sizeof(nw_id) - 1) {
			strncpy(nw_id, resp_buf, sizeof(nw_id));
			replace_line_change(nw_id, sizeof(nw_id));
			hal_info(HAL_DBG_WIFI, "NWID %s\n", nw_id);
		}
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "SET_NETWORK %s mode 5", nw_id);
	if (str_len)
		ret = wifi_hal_send_wpa_mesh_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to set mesh mode\n");
		return -1;
	}
	free(cmd_buf);

	// set bandwidth
	ret = wifi_debugfs_write(sc, "chanbw", config->bw, index);
	if (ret)
		hal_warn(HAL_DBG_WIFI, "failed to set bandwidth, card not supporting?\n");

	ret = wifi_hal_set_txpower(nl_ctx, index, config);
	if (ret<0)
		hal_warn(HAL_DBG_WIFI, "failed to set tx_power, card not supporting?\n");

	ret = wifi_hal_set_distance(nl_ctx, index, config);
	if (ret<0)
		hal_warn(HAL_DBG_WIFI, "failed to set distance, card not supporting?\n");

	ret = wifi_hal_set_country(nl_ctx, index, config);
	if (ret<0)
		hal_warn(HAL_DBG_WIFI, "failed to set country, card not supporting?\n");

	str_len = asprintf(&cmd_buf, (const char*) "SET_NETWORK %s ssid \"%s\"", nw_id, config->ssid);
	if (str_len)
		ret = wifi_hal_send_wpa_mesh_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to set mesh ssid\n");
		return -1;
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "SET_NETWORK %s frequency %s", nw_id, config->freq);
	if (str_len)
		ret = wifi_hal_send_wpa_mesh_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to set mesh freq\n");
		return -1;
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "SET_NETWORK %s key_mgmt %s", nw_id, config->enc);
	if (str_len)
		ret = wifi_hal_send_wpa_mesh_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to set mesh key mgmt\n");
		return -1;
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "SET_NETWORK %s psk \"%s\"", nw_id, config->key);
	if (str_len)
		ret = wifi_hal_send_wpa_mesh_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to set mesh psk\n");
		return -1;
	}
	free(cmd_buf);

	str_len = asprintf(&cmd_buf, (const char*) "MESH_GROUP_ADD %s", nw_id);
	if (str_len)
		ret = wifi_hal_send_wpa_mesh_command(sc->wpa_ctx, index, cmd_buf, resp_buf, &len);
	else
		return -1;

	if (ret || strncmp(resp_buf, "OK", 2) != 0) {
		hal_err(HAL_DBG_WIFI, "failed to enable mesh\n");
		return -1;
	}
	free(cmd_buf);

	hal_info(HAL_DBG_WIFI, "successfully enabled mesh ess%s on mesh vif\n", config->ssid);
	return 0;
}

#pragma GCC diagnostic pop
