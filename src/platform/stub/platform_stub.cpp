#include <cerrno>
#include <cstdio>
#include <cstring>

#include "../../../inc/platform/platform_services.hpp"

namespace platform {

class ShellStub : public IShellCommand {
public:
	int run(const char *cmd, char *resp, int resp_size) override
	{
		(void)cmd;
		if (resp && resp_size > 0)
			resp[0] = '\0';
		return 0;
	}
};

class DebugFsStub : public IDebugFs {
public:
	int init(struct wifi_softc *sc, int index) override
	{
		(void)sc;
		(void)index;
		return -EACCES;
	}

	int read(struct wifi_softc *sc, const char *filename, char *buf, int buf_size,
		 int index) override
	{
		(void)sc;
		(void)filename;
		(void)buf;
		(void)buf_size;
		(void)index;
		return -1;
	}

	int write(struct wifi_softc *sc, const char *filename, const char *cmd,
		  int index) override
	{
		(void)sc;
		(void)filename;
		(void)cmd;
		(void)index;
		return -1;
	}

	int search(struct wifi_softc *sc, const char *filename, const char *substring,
		   int index) override
	{
		(void)sc;
		(void)filename;
		(void)substring;
		(void)index;
		return 0;
	}

	int captureSpectralScan(struct wifi_softc *sc, int index) override
	{
		(void)sc;
		(void)index;
		return -ENOTSUP;
	}
};

class ModemBackendStub : public IModemBackend {
public:
	int findModemDevice(char *resp_buf, int len) override
	{
		(void)resp_buf;
		(void)len;
		return -1;
	}

	int getWwanIface(const char *modem, char *resp_buf, int len) override
	{
		(void)modem;
		(void)resp_buf;
		(void)len;
		return -1;
	}

	int setRawIpMode(const char *wwan) override
	{
		(void)wwan;
		return -1;
	}

	int startNetwork(const char *modem, const char *apn) override
	{
		(void)modem;
		(void)apn;
		return -1;
	}
};

std::unique_ptr<IShellCommand> create_shell_stub()
{
	return std::make_unique<ShellStub>();
}

std::unique_ptr<IDebugFs> create_debugfs_stub()
{
	return std::make_unique<DebugFsStub>();
}

std::unique_ptr<IModemBackend> create_modem_backend_stub()
{
	return std::make_unique<ModemBackendStub>();
}

} // namespace platform
