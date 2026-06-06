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

int wifi_hal_ctrl_recv(struct wifi_softc *sc, int *index, char *reply, size_t *reply_len)
{
	struct wpa_ctrl_ctx *ctx = (wpa_ctrl_ctx *)sc->wpa_ctx;
	int res, i;
	struct pollfd fds[WIFI_RADIO_MAX+1];
	int wpa_fd;

	for (i=0; i < WIFI_RADIO_MAX; i++) {
		if (!ctx[i].ctrl) {
			hal_err(HAL_DBG_WIFI, "ctrl socket not opened for radio %d\n", i);
			return -1;
		}
	}

	memset(fds, 0, (WIFI_RADIO_MAX+1) * sizeof(struct pollfd));
	fds[0].fd = STDIN_FILENO;
	fds[0].events |= POLLIN;
	fds[0].revents = 0;

	for (i=1; i < WIFI_RADIO_MAX+1; i++) {
		wpa_fd = wpa_ctrl_get_fd(ctx[i-1].monitor);
		fds[i].fd = wpa_fd;
		fds[i].events |= POLLIN;
		fds[i].revents = 0;
	}

	res = poll(fds, sc->radio_amount+1, -1);
	if (res < 0) {
		hal_err(HAL_DBG_WIFI, "poll failed = %d", res);
		return res;
	}

	for (i=0; i < sc->radio_amount; i++) {
		if (wpa_ctrl_pending(ctx[i].monitor)>0) {
			hal_info(HAL_DBG_WIFI, "--- wpa_socket receive %d - %s ---\n", i, sc->nl_ctx.ifname[i]);
			res = wpa_ctrl_recv(ctx[i].monitor, reply, reply_len);
			*index = i;
			return res;
		}
	}

	hal_err(HAL_DBG_WIFI, "sockets terminated already!\n");
	return -1;
}

int wifi_hal_wait_on_event(struct wifi_softc *sc, int *index, char *buf, size_t buflen)
{
	struct wpa_ctrl_ctx *ctx = (wpa_ctrl_ctx *)sc->wpa_ctx;
	size_t nread = buflen - 1;
	int result, i;

	for (i=0; i < WIFI_RADIO_MAX; i++) {
		if (!ctx[i].monitor) {
			hal_err(HAL_DBG_WIFI, "monitor Connection not opened\n");
			strncpy(buf, WPA_EVENT_TERMINATING " - connection closed", buflen - 1);
			buf[buflen - 1] = '\0';
			return (int) strlen(buf);
		}
	}

	result = wifi_hal_ctrl_recv(sc, index, buf, &nread);
	if (result < 0) {
		hal_err(HAL_DBG_WIFI, "wifi_ctrl_recv failed: %s\n", strerror(errno));
		strncpy(buf, WPA_EVENT_TERMINATING " - recv error\n", buflen-1);
		buf[buflen-1] = '\0';
		return (int)strlen(buf);
	}

	buf[nread] = '\0';
	hal_info(HAL_DBG_WIFI, "WiFi HAL: wait_for_event: result=%d nread=%ld string=\"%s\"\n", result, nread, buf);
	/* Check for EOF on the socket */
	if (result == 0 && nread == 0) {
		hal_debug(HAL_DBG_WIFI, "got EOF on monitor socket\n");
		strncpy(buf, WPA_EVENT_TERMINATING " - signal 0 received", buflen-1);
		buf[buflen-1] = '\0';
		return (int)strlen(buf);
	}
	/* strip verbose info from event */
	if (buf[0] == '<') {
		char *match = strchr(buf, '>');
		if (match != nullptr) {
			nread -= (match+1-buf);
			char *temp = (char*)strdup(buf);
			memmove(temp, match+1, nread+1);
			strncpy(buf, temp, buflen);
			free(temp);
		}
	}

	return (int)nread;
}

int str_starts(const char *str, const char *start)
{
    return strncmp(str, start, strlen(start)) == 0;
}

wifi_SystemEvent wifi_hal_map_wpa_event_to_state(char *event, int len) {

    if (str_starts(event, WPA_EVENT_DISCONNECTED)) {
        return DISCONNECTED_EVENT;
    } else if (str_starts(event, AP_EVENT_ENABLED)) {  // handle AP startup
        return AP_ENABLED_EVENT;
    } else if (str_starts(event, MESH_GROUP_STARTED)) {   // starting mesh group
        return STARTUP_STAGE_2_EVENT;
    } else if (str_starts(event, MESH_PEER_CONNECTED)) {  // other node connects to created mesh group
        return CONNECTED_EVENT;
    } else if (str_starts(event, MESH_PEER_DISCONNECTED)) {
        return DISCONNECTED_EVENT;
//    } else if (str_starts(event, WPA_EVENT_CHANNEL_SWITCH_STARTED)) {
//        return error_event;
//    } else if (str_starts(event, AP_EVENT_DISABLED)) {
//        return error_event;
//    } else if (str_starts(event, MESH_GROUP_REMOVED)) {
//        return error_event;
//     } else if (str_starts(event, P2P_EVENT_GROUP_STARTED)) {
//        return error_event;
//    } else if (str_starts(event, P2P_EVENT_GROUP_REMOVED)) {
//        return error_event;
//    } else if (str_starts(event, P2P_EVENT_CROSS_CONNECT_ENABLE)) {
//        return error_event;
//    } else if (str_starts(event, P2P_EVENT_CROSS_CONNECT_DISABLE)) {
//        return error_event;
//    } else if (str_starts(event, P2P_EVENT_GO_NEG_FAILURE)) {
//        return error_event;
//    } else if (str_starts(event, WPS_EVENT_SUCCESS)) {
//        return error_event;
//    } else if (str_starts(event, WPS_EVENT_ACTIVE)) {
//        return error_event;
//    } else if (str_starts(event, WPS_EVENT_TIMEOUT)) {
//        return error_event;
//    } else if (str_starts(event, WPS_EVENT_FAIL)) {
//        return error_event;
//    } else if (str_starts(event, AP_STA_CONNECTED)) {
//        return error_event;
//    } else if (str_starts(event, AP_STA_DISCONNECTED)) {
//        return error_event;
//    } else if (str_starts(event, ESS_DISASSOC_IMMINENT)) {
//        return error_event;
//    } else if (str_starts(event, HS20_SUBSCRIPTION_REMEDIATION)) {
//        return error_event;
//    } else if (str_starts(event, HS20_DEAUTH_IMMINENT_NOTICE)) {
//        return error_event;
//    } else if (str_starts(event, HS20_T_C_ACCEPTANCE)) {
//        return error_event;
//    } else if (str_starts(event, DPP_EVENT_CONF_RECEIVED)) {
//        return error_event;
//    } else if (str_starts(event, DPP_EVENT_CONFOBJ_AKM)) {
//        return error_event;
//    } else if (str_starts(event, DPP_EVENT_CONFOBJ_SSID)) {
//        return error_event;
//    } else if (str_starts(event, DPP_EVENT_CONNECTOR)) {
//        return error_event;
//    } else if (str_starts(event, DPP_EVENT_CONFOBJ_PASS)) {
//        return error_event;
//    } else if (str_starts(event, DPP_EVENT_CONFOBJ_PSK)) {
//        return error_event;
//    } else if (str_starts(event, DPP_EVENT_C_SIGN_KEY)) {
//        return error_event;
//    } else if (str_starts(event, DPP_EVENT_NET_ACCESS_KEY)) {
//        return error_event;
    } else if (str_starts(event, WPA_EVENT_TERMINATING)) {
        return TERMINATE_EVENT;
    }

    return NO_EVENT;
}

wifi_state connected_handler(struct radio_context *ctx, int index) {
	IWifiHal *wifi = radio_wifi_hal(ctx);

	hal_info(HAL_DBG_WIFI, "RSSI:%d dbm\n", (int8_t)wifi->getRssi(ctx, index));
	return CONNECTED_STATE;
}

wifi_state disconnected_handler(struct radio_context *ctx, int index) {
	IWifiHal *wifi = radio_wifi_hal(ctx);
	char scan_results[4096] = {0};

	/* for test purposes */
	hal_info(HAL_DBG_WIFI, "RSSI:%d dbm\n", (int8_t)wifi->getRssi(ctx, index));
	wifi->getScanResults(ctx, scan_results, index);
	hal_info(HAL_DBG_WIFI, "SCAN RESULTS %s\n", scan_results);

    return DISCONNECTED_STATE;
}

wifi_state init_handler(struct radio_context *ctx, int index) {
	IWifiHal *wifi = radio_wifi_hal(ctx);
	struct wifi_config *config;
	struct wifi_softc *sc = radio_wifi_softc(ctx);

	config = radio_wifi_config(ctx, index);

	if(wifi_debugfs_init(sc, index) != 0) {
		hal_err(HAL_DBG_WIFI, "debugfs initialisation failed!\n");
	}

	if (strncmp(config->mode, "ap", 2) == 0) {
		wifi->createAp(ctx, index);
	} else 	if (strncmp(config->mode, "sta", 3) == 0) {
		wifi->connectAp(ctx, index);
	} else if (strncmp(config->mode, "mesh", 4) == 0) {
		wifi->joinMesh(ctx, index);
	} else {
		return UNKNOWN_STATE;
	}

	return IF_INIT_STAGE_1;
}

wifi_state init_stage_2_handler(struct radio_context *ctx, int index) {
	struct wifi_config *config;
	struct wifi_softc *sc = radio_wifi_softc(ctx);
	struct netlink_ctx *nl_ctx = &sc->nl_ctx;
	int ret = 0;

	config = radio_wifi_config(ctx, index);
	if (strncmp(config->mode, "mesh", 4) == 0) {
		ret = wifi_hal_set_mesh_fwding(nl_ctx, index, config);
		if (ret<0)
			hal_warn(HAL_DBG_WIFI, "failed to set mesh settings, card not supporting?\n");
	}

	return IF_UP_STATE;
}

wifi_state terminate_handler(struct radio_context *ctx, int index) {
	return SHUTDOWN_STATE;
}

using WifiStateMachine = StateMachine<wifi_state, wifi_SystemEvent, wifiEventHandler>;

WifiStateMachine &wifi_state_machine()
{
	static WifiStateMachine machine = [] {
		WifiStateMachine sm;
		sm.on(INIT_STATE, STARTUP_EVENT, init_handler);
		sm.on(IF_INIT_STAGE_1, STARTUP_STAGE_2_EVENT, init_stage_2_handler);
		sm.on(IF_UP_STATE, TERMINATE_EVENT, terminate_handler);
		sm.on(DISCONNECTED_STATE, CONNECTED_EVENT, disconnected_handler);
		sm.on(CONNECTED_STATE, DISCONNECTED_EVENT, connected_handler);
		return sm;
	}();
	return machine;
}

void wifi_events(struct radio_context *ctx)
{
	struct wifi_softc *sc = radio_wifi_softc(ctx);
	char resp_buf[RESP_BUFFER_SIZE] = {0};
	size_t len = sizeof(resp_buf) - 1;
	size_t nread = 0;
	bool loop = true;
	wifi_SystemEvent eNewEvent[WIFI_RADIO_MAX];
	wifi_state state_machine = INIT_STATE;
	int index = -1; // After INIT, correct index is received from wifi_hal_wait_on_event()

	hal_info(HAL_DBG_WIFI, "Initialize StateMachine\n");

	// prepare for state machine and set init_state/startup for radios
	for (int i=0; i<sc->radio_amount; i++) {
		sc->state[i] = INIT_STATE;    // first state for startup
		eNewEvent[i] = STARTUP_EVENT; // init event for startup
	}

	while (loop) {
		if (state_machine != INIT_STATE) {
			// read next events
			hal_info(HAL_DBG_WIFI, "RadioIndex=%d, EventState=%d\n", index, sc->state[index]);
			nread = wifi_hal_wait_on_event(sc, &index, resp_buf, len);
			eNewEvent[index] = wifi_hal_map_wpa_event_to_state(resp_buf, nread);
		} else {
			if (sc->state[index+1] == INIT_STATE) {
				index++;
			} else {
				state_machine = IF_UP_STATE;
				continue;
			}
			hal_debug(HAL_DBG_WIFI, "index++ .... RadioIndex=%d, EventState=%d\n", index, sc->state[index]);
		}

        if (eNewEvent[index] == NO_EVENT) {
            continue;
        }

		for (int i=0; i<sc->radio_amount; i++) {
			if(sc->state[i] == SHUTDOWN_STATE)
				return;
		}

        if ((sc->state[index] < LAST_STATE) && (eNewEvent[index] < LAST_EVENT)) {
			if (!wifi_state_machine().dispatch(sc->state[index], eNewEvent[index], ctx, index))
				hal_warn(HAL_DBG_WIFI, "Not defined state state!!  event=%d\n", eNewEvent[index]);
		} else {
            hal_warn(HAL_DBG_WIFI, "Wifi state machine unknown event!!  event=%d\n", eNewEvent[index]);
		}
    }
}

#pragma GCC diagnostic pop
