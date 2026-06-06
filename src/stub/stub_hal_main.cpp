#include <cerrno>
#include <cstdio>
#include <memory>

#include "debug.h"
#include "radio_hal.h"
#include "radio_hal_factory.hpp"
#include "iradio_hal.hpp"
#include "platform/platform_services.hpp"

namespace {

enum HAL_DEBUG stub_debug_mask(radio_type type)
{
	return type == RADIO_BT ? HAL_DBG_BT : HAL_DBG_BT;
}

const char *stub_radio_name(radio_type type)
{
	return type == RADIO_BT ? "BT" : "15.4";
}

class StubRadioHalImpl : public IRadioHal {
public:
	explicit StubRadioHalImpl(radio_type type) : type_(type) {}

	int open(radio_context *ctx, radio_type type) override
	{
		(void)ctx;
		(void)type;
		hal_warn(stub_debug_mask(type_), "%s HAL open is not implemented\n",
			 stub_radio_name(type_));
		return -ENOTSUP;
	}

	int close(radio_context *ctx, radio_type type) override
	{
		(void)ctx;
		(void)type;
		return 0;
	}

	void eventLoop(radio_context *ctx) override
	{
		(void)ctx;
		hal_info(stub_debug_mask(type_), "%s HAL event loop is not implemented\n",
			 stub_radio_name(type_));
	}

	int getHalVersion(char *version) override
	{
		snprintf(version, 32, "%s-stub-0.1", stub_radio_name(type_));
		return 0;
	}

private:
	radio_type type_;
};

struct radio_context *stub_hal_attach(radio_type type)
{
	std::unique_ptr<radio_context> ctx = std::make_unique<radio_context>();

	ctx->type = type;
	ctx->cmn.type = type;
	ctx->platform = platform::create_services();
	ctx->hal = std::make_unique<StubRadioHalImpl>(type);
	hal_info(stub_debug_mask(type), "%s HAL attach completed (stub)\n",
		 stub_radio_name(type));

	return ctx.release();
}

int stub_hal_detach(radio_context *ctx)
{
	if (!ctx)
		return -1;

	delete ctx;
	return 0;
}

struct radio_context *bt_hal_attach()
{
	return stub_hal_attach(RADIO_BT);
}

int bt_hal_detach(radio_context *ctx)
{
	return stub_hal_detach(ctx);
}

struct radio_context *z_hal_attach()
{
	return stub_hal_attach(RADIO_15_4);
}

int z_hal_detach(radio_context *ctx)
{
	return stub_hal_detach(ctx);
}

struct BtHalRegistrar {
	BtHalRegistrar()
	{
		radio_hal_register(RADIO_BT, {bt_hal_attach, bt_hal_detach});
	}
};

struct ZHalRegistrar {
	ZHalRegistrar()
	{
		radio_hal_register(RADIO_15_4, {z_hal_attach, z_hal_detach});
	}
};

BtHalRegistrar bt_hal_registrar;
ZHalRegistrar z_hal_registrar;

} // namespace
