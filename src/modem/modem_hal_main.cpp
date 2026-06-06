#include <memory>
#include <unistd.h>
#include "debug.h"
#include "radio_hal.h"
#include "radio_hal_factory.hpp"
#include "iradio_hal.hpp"
#include "platform/platform_services.hpp"
#include "modem_hal.h"
#include "modem_hal_private.h"
#include "radio_ipc.hpp"

class ModemHalImpl : public IModemHal {
public:
	int open(radio_context *ctx, radio_type type) override
	{
		return modem_hal_open(ctx, type);
	}

	int close(radio_context *ctx, radio_type type) override
	{
		return modem_hal_close(ctx, type);
	}

	void eventLoop(radio_context *ctx) override
	{
		modem_events(ctx);
	}

	int getHalVersion(char *version) override
	{
		return modem_hal_get_hal_version(version);
	}

	int connect(radio_context *ctx) override
	{
		return modem_hal_connect(ctx);
	}

	int getRssi(radio_context *ctx, int radio_index) override
	{
		return modem_hal_get_rssi(ctx, radio_index);
	}
};

EventPipe *modem_event_pipe = nullptr;

static std::unique_ptr<EventPipe> modem_event_pipe_storage;

struct radio_context *modem_hal_attach() {
	std::unique_ptr<radio_context> ctx = std::make_unique<radio_context>();
	std::unique_ptr<modem_softc> sc = std::make_unique<modem_softc>();
	int ret;

	ctx->type = RADIO_MODEM;
	ctx->cmn.type = RADIO_MODEM;
	ctx->platform = platform::create_services();
	sc->platform_svc = ctx->platform.get();
	ctx->modem_private = std::move(sc);
	ctx->hal = std::make_unique<ModemHalImpl>();
	hal_info(HAL_DBG_MODEM, "Modem HAL attach completed\n");

	modem_event_pipe_storage = std::make_unique<EventPipe>();
	modem_event_pipe = modem_event_pipe_storage.get();
	ret = modem_event_pipe->open();
	if (ret)
		hal_err(HAL_DBG_MODEM, "Modem communication pipe create\n");

	return ctx.release();
}

int modem_hal_detach(struct radio_context *ctx) {
	if (!ctx)
		return -1;

	modem_event_pipe = nullptr;
	modem_event_pipe_storage.reset();

	delete ctx;

	hal_info(HAL_DBG_MODEM, "MODEM HAL detach completed\n");
	return 0;
}

namespace {

struct ModemHalRegistrar {
	ModemHalRegistrar()
	{
		radio_hal_register(RADIO_MODEM, {modem_hal_attach, modem_hal_detach});
	}
};

ModemHalRegistrar modem_hal_registrar;

} // namespace

