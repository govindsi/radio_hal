#include <cstring>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include <memory>
#include <sys/ioctl.h>
#include "radio_hal.h"
#include "iradio_hal.hpp"
#include "platform/platform_services.hpp"
#include "modem_hal.h"
#include "modem_hal_private.h"
#include "at/atchannel.h"
#include "at/at_tok.h"
#include "at/misc.h"
#include "at/ril.h"
#include "debug.h"
#include "radio_hal_yaml.h"
#include "state_machine.hpp"

int modem_fds[2];

static int str_starts(const char *str, const char *start) {
	return strncmp(str, start, strlen(start)) == 0;
}

static int parse_technology_response(const char *response, int *current, int32_t *preferred) {
	int err;
	char *line, *p;
	int ct;
	int32_t pt = 0;
	line = p = strdup(response);

	RLOGD("Response: %s", line);
	err = at_tok_start(&p);
	if (err || !at_tok_hasmore(&p)) {
		RLOGD("err: %d. p: %s", err, p);
		free(line);
		return -1;
	}
	err = at_tok_nextint(&p, &ct);
	if (err) {
		free(line);
		return -1;
	}
	if (current) *current = ct;
	RLOGD("line remaining after int: %s", p);
	err = at_tok_nexthexint(&p, &pt);
	if (err) {
		free(line);
		return 1;
	}
	if (preferred) {
		*preferred = pt;
	}
	free(line);
	return 0;
}

static void at_event_handler(const char *s, const char *sms_pdu) {
	char *line = nullptr, *p;
	int err;
	int retval;
	struct radio_hal_msg_buffer modem_msg_buffer = {0,radio_type(0),0, {0}};

	hal_info(HAL_DBG_MODEM, "at_event_handler: %s %s\n", s, sms_pdu);

	/* init event message */
	modem_msg_buffer.sender = RADIO_MODEM;

	if (str_starts(s, "%CTZV:")) {
		char *response;
		line = p = strdup(s);
		at_tok_start(&p);
		err = at_tok_nextstr(&p, &response);
		if (err != 0) {
			hal_err(HAL_DBG_MODEM, "invalid NITZ line %s\n", s);
		} else {
			if (sizeof(modem_msg_buffer.mtext) > strlen(response)-1)
				strncpy(modem_msg_buffer.mtext, response, sizeof(modem_msg_buffer.mtext));
			modem_msg_buffer.event = MODEM_NITZ_EVENT;
		}
		free(line);
	} else if (str_starts(s,"+CREG:") || str_starts(s, "+CGREG:")) {
		if (sizeof(modem_msg_buffer.mtext) > strlen(s)-1)
			strncpy(modem_msg_buffer.mtext, s, sizeof(modem_msg_buffer.mtext));
		modem_msg_buffer.event = MODEM_REGISTRATION_EVENT;
	} else if (str_starts(s, "+CGEV:")) {
		/* Really, we can ignore NW CLASS and ME CLASS events here,
		 * but right now we don't since extranous
		 * RIL_UNSOL_DATA_CALL_LIST_CHANGED calls are tolerated
		 */
		/* can't issue AT commands here -- call on main thread */
		if (sizeof(modem_msg_buffer.mtext) > strlen(s)-1)
			strncpy(modem_msg_buffer.mtext, s, sizeof(modem_msg_buffer.mtext));
		modem_msg_buffer.event = MODEM_DATA_CALL_EVENT;
	} else if (str_starts(s, "+CTEC: ")) {
		int tech, mask;
		switch (parse_technology_response(s, &tech, NULL)) {
			case -1: // no argument could be parsed.
				RLOGE("invalid CTEC line %s\n", s);
				break;
			case 1: // current mode correctly parsed
			case 0: // preferred mode correctly parsed
				mask = 1 << tech;
				if (mask != MDM_GSM && mask != MDM_CDMA &&
					mask != MDM_WCDMA && mask != MDM_LTE) {
					RLOGE("Unknown technology %d\n", tech);
				} else {
					if (sizeof(modem_msg_buffer.mtext) > strlen(s)-1)
						strncpy(modem_msg_buffer.mtext, s, sizeof(modem_msg_buffer.mtext));
					modem_msg_buffer.event = MODEM_CELLULAR_TECH_EVENT;
				}
				break;
		}
	} else if (str_starts(s, "+CFUN: 0")) {
		if (sizeof(modem_msg_buffer.mtext) > strlen(s)-1)
			strncpy(modem_msg_buffer.mtext, s, sizeof (modem_msg_buffer.mtext));
		modem_msg_buffer.event = MODEM_OFF_EVENT;
/*	} else if (str_starts(s, "+QIND: PB DONE")) {
		if (sizeof(modem_msg_buffer.mtext) > strlen(s)-1)
			strncpy(modem_msg_buffer.mtext, s, sizeof(modem_msg_buffer.mtext));
		modem_msg_buffer.event = REGISTRATION_EVENT; */
	} else {
		if (sizeof(modem_msg_buffer.mtext) > strlen(s)-1)
			strncpy(modem_msg_buffer.mtext, s, sizeof(modem_msg_buffer.mtext));
		modem_msg_buffer.event = MODEM_NO_EVENT;
	}

    retval = fcntl(modem_fds[1], F_SETFL, fcntl(modem_fds[1], F_GETFL) | O_NONBLOCK);
	if (retval)
		hal_err(HAL_DBG_MODEM, "Ret from fcntl: %d\n", retval);

	retval = write(modem_fds[1], &modem_msg_buffer, sizeof(struct radio_hal_msg_buffer));
	if (!retval)
		hal_err(HAL_DBG_MODEM, "Ret from write: %d\n", retval);
}

platform::IModemBackend *modem_platform_backend(struct modem_softc *sc)
{
	if (!sc || !sc->platform_svc || !sc->platform_svc->modem_backend)
		return nullptr;
	return sc->platform_svc->modem_backend.get();
}

int prepare_cmd_buf(char *buf, size_t len, const char *fmt, ...) {
	va_list args;

	if (buf != nullptr && fmt != nullptr) {
		memset(buf, 0, len - 1);
		va_start (args, fmt);
		vsnprintf(buf, len, fmt, args);
		va_end (args);
	} else
		return -1;

	return 0;
}

int modem_hal_find_modem(struct modem_softc *sc, char *resp_buf, int len) {
	platform::IModemBackend *backend = modem_platform_backend(sc);
	if (!backend) {
		hal_err(HAL_DBG_MODEM, "modem platform backend unavailable\n");
		return -1;
	}

	if (backend->findModemDevice(resp_buf, len) < 0) {
		hal_err(HAL_DBG_MODEM, "failed to get modem\n");
		return -1;
	}

	hal_debug(HAL_DBG_MODEM, "modem |%s|\n", resp_buf);

	return 0;
}

int modem_hal_find_wwan(struct modem_softc *sc, char *resp_buf, int len) {
	platform::IModemBackend *backend = modem_platform_backend(sc);
	if (!backend) {
		hal_err(HAL_DBG_MODEM, "modem platform backend unavailable\n");
		return -1;
	}

	if (backend->getWwanIface(sc->modem, resp_buf, len) < 0) {
		hal_err(HAL_DBG_MODEM, "failed to get wwan\n");
		return -1;
	}

	hal_info(HAL_DBG_MODEM, "wwan |%s|\n", resp_buf);
	return 0;
}

int modem_hal_get_hal_version(char *version) {
	snprintf(version, 32, "%d.%d", MODEM_RADIO_HAL_MAJOR_VERSION, MODEM_RADIO_HAL_MINOR_VERSION);
	return 0;
}

int modem_hal_check_modem() {
	int err = 0;
	char *manufacturer;
	char *model;
	ATResponse *at_response = nullptr;
	const int mm_lenght = 10;
	manufacturer = (char *) calloc(mm_lenght, sizeof(char));
	model = (char *) malloc(mm_lenght);

	err = at_send_command_singleline("AT+GMI", "", &at_response);
	if (err != 0)
		goto error;
	strncpy(manufacturer, at_response->p_intermediates->line, mm_lenght-1);

	err = at_send_command_singleline("AT+GMM", "", &at_response);
	if (err != 0)
		goto error;
	strncpy(model, at_response->p_intermediates->line, mm_lenght-1);


	hal_info(HAL_DBG_MODEM, "Manufacturer: %s\n", manufacturer);
	hal_info(HAL_DBG_MODEM, "Model: %s\n", model);

	if (strcmp(manufacturer, "Quectel") == 0 && strcmp(model, "EG25") == 0) {
		hal_info(HAL_DBG_MODEM, "Modem is supported and tested\n");
	}
	else {
		hal_warn(HAL_DBG_MODEM, "Modem is not supported and tested with Radio HAL\n");
		goto error;
	}

	at_response_free(at_response);
	free(manufacturer);
	free(model);
	return err;
error:
	at_response_free(at_response);
	free(manufacturer);
	free(model);
	return -1;
}

int modem_hal_serial_attach(struct modem_softc *sc) {
	int ret = 0;
	char resp_buf[RESP_BUFFER_SIZE] = {0};
	size_t len = sizeof(resp_buf) - 1;
	platform::IModemBackend *backend = modem_platform_backend(sc);
	int err;

	err = at_handshake();
	if (err) {
		hal_err(HAL_DBG_MODEM, "Failed to handshake %d\n", err);
		return -1;
	}

	/* model/manufacturer check AT+GMI / AT+GMM and continue if match*/
	ret = modem_hal_check_modem();
	if (ret) {
		hal_err(HAL_DBG_MODEM, "Failed in modem detection\n");
		return -1;
	}

	ret = modem_hal_find_modem(sc, resp_buf, len);
	if (ret) {
		hal_err(HAL_DBG_MODEM, "Failed modem_hal_get_modem()\n");
		return -1;
	}
	strcpy(sc->modem, resp_buf);

	ret = modem_hal_find_wwan(sc, resp_buf, len);
	if (ret) {
		hal_err(HAL_DBG_MODEM, "Failed modem_hal_get_wwan()\n");
		return -1;
	}
	strcpy(sc->wwan, resp_buf);

	if (!backend || backend->setRawIpMode(sc->wwan) < 0) {
		hal_err(HAL_DBG_MODEM, "Failed to turn on wwan raw_ip mode\n");
		return -1;
	}

	return 0;
}

void modem_hal_serial_detach(struct modem_softc *sc) {
	at_close();
}

int modem_hal_open(struct radio_context *ctx, enum radio_type type) {
	int err = 0;
	struct modem_softc *sc = radio_modem_softc(ctx);
	struct modem_config *config = radio_modem_config(ctx);

	hal_info(HAL_DBG_MODEM, "modem HAL open %s\n", config->at_serial);
	sc->atif = open(config->at_serial, O_RDWR | O_NOCTTY | O_SYNC);
	if (!sc->atif) {
		hal_err(HAL_DBG_MODEM, "Failed to open %s!\n", config->at_serial);
		return -1;
	}

	ioctl(sc->atif, TCFLSH, 2);
	at_open(sc->atif, &at_event_handler);

	err = modem_hal_serial_attach(sc);
	if (err) {
		hal_err(HAL_DBG_MODEM, "failed to register modem\n");
		return -1;
	}
	return 0;
}

int modem_hal_close(struct radio_context *ctx, enum radio_type type) {
	struct modem_softc *sc = radio_modem_softc(ctx);

	hal_info(HAL_DBG_MODEM, "modem HAL close\n");

	at_send_command("AT+CFUN=4", nullptr);

	modem_hal_serial_detach(sc);
	sc->atif = 0;

	return 0;
}
