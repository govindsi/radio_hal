#include "../../inc/platform/platform_services.hpp"

namespace platform {

std::unique_ptr<Services> create_services()
{
	auto services = std::make_unique<Services>();

#ifndef RADIO_HAL_PLATFORM_STUB
	services->shell = create_shell_linux();
	services->debugfs = create_debugfs_linux(services->config, services->shell.get());
	services->modem_backend =
		create_modem_backend_linux(services->config, services->shell.get());
#else
	services->shell = create_shell_stub();
	services->debugfs = create_debugfs_stub();
	services->modem_backend = create_modem_backend_stub();
#endif

	return services;
}

} // namespace platform
