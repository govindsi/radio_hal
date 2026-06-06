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

int modem_hal_check_pin_status(struct radio_context *ctx) {
	ATResponse *at_response = nullptr;
	int ret = 0;
	int err = 0;
	char *cpinLine;
	char *cpinResult;

	ret = at_send_command_singleline("AT+CPIN?", "+CPIN:", &at_response);

	if (ret != 0) {
		ret = SIM_NOT_READY;
		goto done;
	}

	switch (at_get_cme_error(at_response)) {
		case CME_SUCCESS:
			hal_info(HAL_DBG_MODEM, "SIM PIN OK\n");
			break;
		case CME_SIM_NOT_INSERTED:
			ret = SIM_ABSENT;
			hal_info(HAL_DBG_MODEM, "SIM Card Absent\n");
			goto done;
		default:
			ret = SIM_NOT_READY;
			hal_info(HAL_DBG_MODEM, "SIM Not Ready\n");
			goto done;
	}

	/* CPIN? has succeeded, now look at the result */
	cpinLine = at_response->p_intermediates->line;
	err = at_tok_start(&cpinLine);
	if (err < 0) {
		ret = SIM_NOT_READY;
		goto done;
	}
	err = at_tok_nextstr(&cpinLine, &cpinResult);
	if (err < 0) {
		ret = SIM_NOT_READY;
		goto done;
	}

	if (0 == strcmp(cpinResult, "SIM PIN")) {
		ret = SIM_PIN;
		goto done;
	} else if (0 == strcmp(cpinResult, "SIM PUK")) {
		ret = SIM_PUK;
		goto done;
	} else if (0 != strcmp(cpinResult, "READY"))  {
		/* we're treating unsupported lock types as "sim absent" */
		ret = SIM_ABSENT;
		goto done;
	}
	at_response_free(at_response);
	at_response = nullptr;
	cpinResult = nullptr;
	ret = SIM_READY;
done:
	at_response_free(at_response);
	at_response = nullptr;
	return ret;
}

int modem_hal_get_numretries (int request) {
	ATResponse *p_response = nullptr;
	ATLine *p_cur = nullptr;
	int err;
	char *fac = nullptr;
	int pin1_remaining_times;
	int puk1_remaining_times;
	int pin2_remaining_times;
	int puk2_remaining_times;

	err = at_send_command_multiline("AT+QPINC?", "+QPINC", &p_response);

	if(err < 0  || p_response == nullptr || p_response->success == 0) goto error;

	for (p_cur = p_response->p_intermediates; p_cur != nullptr;p_cur = p_cur->p_next)
	{
		char *line = p_cur->line;

		at_tok_start(&line);

		err = at_tok_nextstr(&line,&fac);
		if(err < 0) goto error;

		if(!strncmp(fac,"SC",2))
		{
			err = at_tok_nextint(&line,&pin1_remaining_times);
			if(err < 0) goto error;
			err = at_tok_nextint(&line,&puk1_remaining_times);
			if(err < 0) goto error;
		}
		else if(!strncmp(fac,"P2",2))
		{
			err = at_tok_nextint(&line,&pin2_remaining_times);
			if(err < 0) goto error;
			err = at_tok_nextint(&line,&puk2_remaining_times);
			if(err < 0) goto error;
		}
		else
			goto error;
	}
	//printf("PIN1:%d\nPIN2:%d\nPUK1:%d\nPUK2:%d\n",pin1_remaining_times,pin2_remaining_times,puk1_remaining_times,puk2_remaining_times);

	free(p_response);
	free(p_cur);

	switch(request)
	{
		case RIL_REQUEST_SET_FACILITY_LOCK:
		case RIL_REQUEST_ENTER_SIM_PIN:
		case RIL_REQUEST_CHANGE_SIM_PIN:
			return pin1_remaining_times;
		case RIL_REQUEST_ENTER_SIM_PIN2:
		case RIL_REQUEST_CHANGE_SIM_PIN2:
			return pin2_remaining_times;
		case RIL_REQUEST_ENTER_SIM_PUK:
			return puk1_remaining_times;
		case RIL_REQUEST_ENTER_SIM_PUK2:
			return puk2_remaining_times;
		default:
			return -1;
	}

error:
	return -1;
}


int enter_sim_pin(char *pin2) {
	ATResponse *atresponse = nullptr;
	int err;
	int ret = -1;  /* generic failure */
	//ATCmeError cme_error_code = -1;
	char *cpinLine = nullptr;
	char *cpinResult = nullptr;
	char *cmd = nullptr;
	int cmd_size = sizeof("AT+CPIN=\"12345678\"\n");

	cmd = (char*)malloc(cmd_size);
	prepare_cmd_buf(cmd, cmd_size , (const char*)"AT+CPIN=\"%s\"", pin2);
	err = at_send_command(cmd, &atresponse);

	if (err < 0)
		goto exit;

	if (atresponse->success == 0) {
		ret = -1;
		goto exit;
	}

	at_response_free(atresponse);
	atresponse = nullptr;

	/* CPIN set has succeeded, now look at the result. */
	err = at_send_command_singleline("AT+CPIN?", "+CPIN:", &atresponse);

	if (err < 0 || atresponse->success == 0)
		goto exit;

	cpinLine = atresponse->p_intermediates->line;

	if (at_tok_start(&cpinLine) < 0)
		goto exit;

	if (at_tok_nextstr(&cpinLine, &cpinResult) < 0)
		goto exit;

	if (0 == strcmp(cpinResult, "READY"))
		ret = 0;
	else if (0 == strcmp(cpinResult, "SIM PIN2"))
		ret = -2;
	else if (0 == strcmp(cpinResult, "SIM PUK2"))
		ret = -3;
	else
		ret = -4;

exit:
	free(cmd);
	at_response_free(atresponse);
	return ret;
}

int modem_hal_get_registration_status()
{
	int err;
	char **responseStr = nullptr;
	ATResponse *p_response = nullptr;
	char *line;
	int urc;
	int registration_status;
	int wait_count = 0;

restart:

	err = at_send_command_singleline("AT+CGREG?", "+CGREG:", &p_response);
	if (err != 0)
		goto error;

	line = p_response->p_intermediates->line;

	err = at_tok_start(&line);
	if (err < 0)
		goto error;

	err = at_tok_nextint(&line,&urc);
	if (err < 0)
		goto error;


	/* Registration status values:
	 * 	0 Not registered. MT is not currently searching an operator to register to. The UE is in
			GMM state GMM-NULL or GMM-DEREGISTERED-INITIATED. The GPRS service is
			disabled, but the UE is allowed to attach for GPRS if requested by the user.
		1 Registered, home network. The UE is in GMM state GMM-REGISTERED or
			 GMM-ROUTING-AREA-UPDATING-INITIATED INITIATED on the home PLMN.
		2 Not registered, but MT is currently trying to attach or searching an operator to register
			to. UE is in GMM state GMM-DEREGISTERED or GMM-REGISTERED-INITIATED.
			The GPRS service is enabled, but an allowable PLMN is currently not available. The
			UE will start a GPRS attach as soon as an allowable PLMN is available.
		3 Registration denied. The UE is in GMM state GMM-NULL. The GPRS service is
			disabled, and the UE is not allowed to attach for GPRS if requested by the user.
		4 Unknown
		5 Registered, roaming
	 *
	 */

	err = at_tok_nextint(&line, &registration_status);
	if (err < 0)
		goto error;

	wait_count++;
	if (wait_count > 10) goto error;
	switch ((RIL_RegState)registration_status){
		case RIL_NOT_REG_AND_NOT_SEARCHING:
			hal_info(HAL_DBG_MODEM, "RIL_RegState RIL_NOT_REG_AND_NOT_SEARCHING\n");
			sleep(1);
			goto restart;
			break;
		case RIL_REG_HOME:
			hal_info(HAL_DBG_MODEM, "RIL_RegState RIL_REG_HOME\n");
			break;
		case RIL_NOT_REG_AND_SEARCHING:
			hal_info(HAL_DBG_MODEM, "RIL_RegState RIL_NOT_REG_AND_SEARCHING\n");
			sleep(1);
			goto restart;
			break;
		case RIL_REG_DENIED:
			hal_info(HAL_DBG_MODEM, "RIL_RegState RIL_REG_DENIED\n");
			break;
		case RIL_UNKNOWN:
			hal_info(HAL_DBG_MODEM, "RIL_RegState RIL_UNKNOWN\n");
			sleep(1);
			goto restart;
			break;
		case RIL_REG_ROAMING:
			hal_info(HAL_DBG_MODEM, "RIL_RegState RIL_REG_ROAMING\n");
			break;
		case RIL_NOT_REG_AND_EMERGENCY_AVAILABLE_AND_NOT_SEARCHING:
		case RIL_NOT_REG_AND_EMERGENCY_AVAILABLE_AND_SEARCHING:
		case RIL_REG_DENIED_AND_EMERGENCY_AVAILABLE:
		case RIL_UNKNOWN_AND_EMERGENCY_AVAILABLE:
			/* not handled as interested about data reg state */
			hal_info(HAL_DBG_MODEM, "RIL_RegState not handled %d\n", registration_status);
			break;
	}

	free(responseStr);
	at_response_free(p_response);
	return registration_status;

error:
	free(responseStr);
	at_response_free(p_response);
	return -1;
}

int modem_hal_connect(struct radio_context *ctx) {
	struct modem_softc *sc = radio_modem_softc(ctx);
	struct modem_config *config = radio_modem_config(ctx);
	platform::IModemBackend *backend = modem_platform_backend(sc);
	int ret = 0;
	int pin1_retries = 0;
	ATResponse *p_response = nullptr;

	ret = modem_hal_check_pin_status(ctx);

	switch(ret) {
		case SIM_ABSENT:
			hal_err(HAL_DBG_MODEM, "SIM_ABSENT Please insert SIM card\n");
			return -1;
		case SIM_NOT_READY:
			hal_err(HAL_DBG_MODEM, "SIM_NOT_READY ??\n");
			return -1;
		case SIM_READY:
			hal_info(HAL_DBG_MODEM, "SIM_READY for connection\n");
			break;
		case SIM_PIN:
			hal_info(HAL_DBG_MODEM, "SIM_PIN verification needed\n");
			pin1_retries = modem_hal_get_numretries(RIL_REQUEST_CHANGE_SIM_PIN);
			hal_info(HAL_DBG_MODEM, "SIM PIN retries = %d\n", pin1_retries);
			// don't use the last retry (if you don't have PUK code)
			if (pin1_retries > 1) {
				ret = enter_sim_pin(config->pin);
				if (ret) {
					hal_err(HAL_DBG_MODEM, "SIM PIN verify failed\n");
					return -1;
				}
				else
					hal_info(HAL_DBG_MODEM, "SIM PIN verified\n");
			}
			else {
				hal_err(HAL_DBG_MODEM, "Only 1 SIM PIN retry left, not used by radio_hal\n");
				return -1;
			}
			break;
		case SIM_PUK:
			hal_info(HAL_DBG_MODEM, "SIM_PUK verification needed\n");
			return -1;
	}

	/* todo double check needed initialisations */

	/*  No auto-answer */
	at_send_command("ATS0=0", NULL);
	/*  Extended errors */
	at_send_command("AT+CMEE=1", NULL);
	/*  Network registration events */
	ret = at_send_command("AT+CREG=2", &p_response);
	/* some handsets -- in tethered mode -- don't support CREG=2 */
	if (ret < 0 || p_response->success == 0) {
		at_send_command("AT+CREG=1", NULL);
	}
	at_response_free(p_response);
	/*  GPRS registration events */
	at_send_command("AT+CGREG=1", NULL);
	/*  Call Waiting notifications */
	at_send_command("AT+CCWA=1", NULL);
	/*  Alternating voice/data off */
	at_send_command("AT+CMOD=0", NULL);
	/*  muted */
	at_send_command("AT+CMUT=1", NULL);
	/*  +CSSU unsolicited supp service notifications */
	at_send_command("AT+CSSN=0,1", NULL);
	/*  no connected line identification */
	at_send_command("AT+COLP=0", NULL);
	/*  HEX character set */
	at_send_command("AT+CSCS=\"HEX\"", NULL);
	/*  USSD unsolicited */
	at_send_command("AT+CUSD=1", NULL);
	/*  Enable +CGEV GPRS event notifications, but don't buffer */
	at_send_command("AT+CGEREP=1,0", NULL);
	/*  SMS PDU mode */
	at_send_command("AT+CMGF=0", NULL);
	/* Turn modem online*/
	at_send_command("AT+CFUN=1", NULL);

	ret = modem_hal_get_registration_status();

	if (ret < 0) {
		hal_err(HAL_DBG_MODEM, "Network registration taking long time, state:%d\n", ret);
		return -1;
	}

	/* todo replace with libqmi API */
	if (!backend || backend->startNetwork(sc->modem, config->apn) < 0) {
		hal_err(HAL_DBG_MODEM, "Failed to connect internet\n");
		return -1;
	}

	hal_info(HAL_DBG_MODEM, "Cellular connection started\n");
	return ret;
}
