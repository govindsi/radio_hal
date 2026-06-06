#ifndef MODEM_HAL_PRIVATE_H
#define MODEM_HAL_PRIVATE_H

#include "modem_hal.h"
#include "radio_hal.h"

namespace platform {
class IModemBackend;
}

class EventPipe;

#define CMD_BUFFER_SIZE (sizeof(char) * 2048)
#define RESP_BUFFER_SIZE (sizeof(char) * 2048)

#define MODEM_RADIO_HAL_MAJOR_VERSION 0
#define MODEM_RADIO_HAL_MINOR_VERSION 1

#define MDM_GSM         0x01
#define MDM_WCDMA       0x02
#define MDM_CDMA        0x04
#define MDM_EVDO        0x08
#define MDM_LTE         0x10

extern EventPipe *modem_event_pipe;

platform::IModemBackend *modem_platform_backend(modem_softc *sc);
int prepare_cmd_buf(char *buf, size_t len, const char *fmt, ...);

int modem_hal_open(radio_context *ctx, radio_type type);
int modem_hal_close(radio_context *ctx, radio_type type);
int modem_hal_connect(radio_context *ctx);
int modem_hal_get_hal_version(char *version);
int modem_hal_get_rssi(radio_context *ctx, int radio_index);

void modem_events(radio_context *ctx);

#endif
