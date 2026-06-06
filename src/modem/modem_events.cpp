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
#include "radio_event.hpp"
#include "radio_ipc.hpp"
#include "at/atchannel.h"
#include "at/at_tok.h"
#include "at/misc.h"
#include "at/ril.h"
#include "debug.h"
#include "radio_hal_yaml.h"
#include "state_machine.hpp"

int modem_hal_get_rssi(struct radio_context *ctx, int radio_index)
{
	ATResponse *atresponse = nullptr;
	RIL_SignalStrength_v6 *signalStrength = nullptr;
	int err;
	char *line;
	int ber;
	int rssi;

	signalStrength = (RIL_SignalStrength_v6 *)malloc(sizeof(RIL_SignalStrength_v6));
	memset(signalStrength, 0, sizeof(RIL_SignalStrength_v6));

	signalStrength->LTE_SignalStrength.signalStrength = -1;
	signalStrength->LTE_SignalStrength.rsrp = -1;
	signalStrength->LTE_SignalStrength.rsrq = -1;
	signalStrength->LTE_SignalStrength.rssnr = -1;
	signalStrength->LTE_SignalStrength.cqi = -1;

	err = at_send_command_singleline("AT+CSQ", "+CSQ:", &atresponse);

	if (err != 0)
		goto cind;

	line = atresponse->p_intermediates->line;

	err = at_tok_start(&line);
	if (err < 0)
		goto cind;

	err = at_tok_nextint(&line,&rssi);
	if (err < 0)
		goto cind;
	signalStrength->GW_SignalStrength.signalStrength = rssi;

	err = at_tok_nextint(&line, &ber);
	if (err < 0)
		goto cind;
	signalStrength->GW_SignalStrength.bitErrorRate = ber;

	at_response_free(atresponse);
	atresponse = nullptr;
	/*
	 * If we get 99 as signal strength. Try AT+CIND to give
	 * some indication on what signal strength we got.
	 *
	 * Android calculates rssi and dBm values from this value, so the dBm
	 * value presented in android will be wrong, but this is an error on
	 * android's end.
	 */
	if (rssi == 99) {
cind:
		at_response_free(atresponse);
		atresponse = nullptr;

		err = at_send_command_singleline("AT+CIND?", "+CIND:", &atresponse);
		if (err != 0)
			goto error;

		line = atresponse->p_intermediates->line;

		err = at_tok_start(&line);
		if (err < 0)
			goto error;

		/* discard the first value */
		err = at_tok_nextint(&line,
							 &signalStrength->GW_SignalStrength.signalStrength);
		if (err < 0)
			goto error;

		err = at_tok_nextint(&line,
							 &signalStrength->GW_SignalStrength.signalStrength);
		if (err < 0)
			goto error;

		signalStrength->GW_SignalStrength.bitErrorRate = 99;

		/* Convert CIND value so Android understands it correctly */
		if (signalStrength->GW_SignalStrength.signalStrength > 0) {
			signalStrength->GW_SignalStrength.signalStrength *= 4;
			signalStrength->GW_SignalStrength.signalStrength--;
		}
	}

	at_response_free(atresponse);
	free(signalStrength);
	atresponse = nullptr;

	// Convert CSQ value to dBm
	return -113 + (rssi * 2);;

error:
	at_response_free(atresponse);
	free(signalStrength);
	atresponse = nullptr;
	return -1;
}

modem_state registration_handler(struct radio_context *ctx, struct radio_hal_msg_buffer *msg) {
	hal_info(HAL_DBG_MODEM, "registration_handler %s\n", msg->mtext);

	return MODEM_IF_UP_STATE;
}

modem_state init_handler(struct radio_context *ctx, struct radio_hal_msg_buffer *msg) {
	IModemHal *modem = radio_modem_hal(ctx);

	hal_info(HAL_DBG_MODEM, "init_handler\n");
	if (modem->connect(ctx)) {
		sleep(1); // due modem booting up todo
		return MODEM_INIT_STATE;
	}

	return MODEM_IF_UP_STATE;
}

using ModemStateMachine = StateMachine<modem_state, modem_SystemEvent, modemEventHandler>;

ModemStateMachine &modem_state_machine()
{
	static ModemStateMachine machine = [] {
		ModemStateMachine sm;
		sm.on(MODEM_INIT_STATE, MODEM_STARTUP_EVENT, init_handler);
		sm.on(MODEM_IF_UP_STATE, MODEM_REGISTRATION_EVENT, registration_handler);
		return sm;
	}();
	return machine;
}

void modem_events(struct radio_context *ctx) {
	bool loop = true;
	struct modem_softc *sc = radio_modem_softc(ctx);
	modem_SystemEvent NewEvent;
	struct radio_hal_msg_buffer modem_msg_buffer = {0, radio_type(0),0, {0}};
	ssize_t size = 0;
	int err;

	sc->state = MODEM_INIT_STATE;
	NewEvent = MODEM_STARTUP_EVENT;

	err = at_send_command("AT+CGREG?\n", nullptr);
	if (err < 0)
		hal_err(HAL_DBG_MODEM, "AT+CREG? failed");

	while (loop) {
		hal_info(HAL_DBG_MODEM, "EventState: %d\n", sc->state);

		if (sc->state != MODEM_INIT_STATE) {
			if (modem_event_pipe)
				size = modem_event_pipe->read(
					reinterpret_cast<RadioEvent &>(modem_msg_buffer));
			NewEvent = (modem_SystemEvent) modem_msg_buffer.event;
		}

		hal_info(HAL_DBG_MODEM, "eNewEvent: %d (size %ld)\n", NewEvent, size);

		if ((sc->state < MODEM_LAST_STATE) && (NewEvent < MODEM_LAST_EVENT)) {
			if (!modem_state_machine().dispatch(sc->state, NewEvent, ctx, &modem_msg_buffer))
				hal_warn(HAL_DBG_MODEM, "Not defined state state!!  %d\n", NewEvent);

		} else {
			hal_warn(HAL_DBG_MODEM, "Not defined event!!  %d\n", NewEvent);
		}
	}
}

