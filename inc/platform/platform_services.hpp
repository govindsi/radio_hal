#ifndef PLATFORM_SERVICES_HPP
#define PLATFORM_SERVICES_HPP

#include <memory>

#include "platform_config.hpp"

struct wifi_softc;

namespace platform {

class IShellCommand {
public:
	virtual ~IShellCommand() = default;
	virtual int run(const char *cmd, char *resp, int resp_size) = 0;
};

class IDebugFs {
public:
	virtual ~IDebugFs() = default;
	virtual int init(struct wifi_softc *sc, int index) = 0;
	virtual int read(struct wifi_softc *sc, const char *filename, char *buf,
			 int buf_size, int index) = 0;
	virtual int write(struct wifi_softc *sc, const char *filename, const char *cmd,
			  int index) = 0;
	virtual int search(struct wifi_softc *sc, const char *filename,
			   const char *substring, int index) = 0;
	virtual int captureSpectralScan(struct wifi_softc *sc, int index) = 0;
};

class IModemBackend {
public:
	virtual ~IModemBackend() = default;
	virtual int findModemDevice(char *resp_buf, int len) = 0;
	virtual int getWwanIface(const char *modem, char *resp_buf, int len) = 0;
	virtual int setRawIpMode(const char *wwan) = 0;
	virtual int startNetwork(const char *modem, const char *apn) = 0;
};

struct Services {
	Config config;
	std::unique_ptr<IShellCommand> shell;
	std::unique_ptr<IDebugFs> debugfs;
	std::unique_ptr<IModemBackend> modem_backend;
};

std::unique_ptr<Services> create_services();

#ifndef RADIO_HAL_PLATFORM_STUB
std::unique_ptr<IShellCommand> create_shell_linux();
std::unique_ptr<IDebugFs> create_debugfs_linux(const Config &config, IShellCommand *shell);
std::unique_ptr<IModemBackend> create_modem_backend_linux(const Config &config,
							  IShellCommand *shell);
#else
std::unique_ptr<IShellCommand> create_shell_stub();
std::unique_ptr<IDebugFs> create_debugfs_stub();
std::unique_ptr<IModemBackend> create_modem_backend_stub();
#endif

} // namespace platform

#endif
