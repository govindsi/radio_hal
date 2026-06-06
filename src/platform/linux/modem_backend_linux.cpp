#include <cstdio>
#include <cstring>

#include "../../../inc/platform/platform_services.hpp"

namespace platform {

namespace {

int replace_trailing_newline(char *buf, size_t size)
{
	const int len = strnlen(buf, size);
	if (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\0')) {
		buf[len - 1] = '\0';
		return 0;
	}
	return -1;
}

} // namespace

class ModemBackendLinux : public IModemBackend {
public:
	ModemBackendLinux(const Config &config, IShellCommand *shell)
		: config_(config), shell_(shell) {}

	int findModemDevice(char *resp_buf, int len) override
	{
		char cmd[128];
		snprintf(cmd, sizeof(cmd), "ls %s | grep cdc", config_.usbmisc_sys_path);
		if (shell_->run(cmd, resp_buf, len) < 0)
			return -1;
		return replace_trailing_newline(resp_buf, (size_t)len);
	}

	int getWwanIface(const char *modem, char *resp_buf, int len) override
	{
		char cmd[256];
		snprintf(cmd, sizeof(cmd), "%s --device=/dev/%s --get-wwan-iface",
			 config_.qmicli_bin, modem);
		if (shell_->run(cmd, resp_buf, len) < 0)
			return -1;
		return replace_trailing_newline(resp_buf, (size_t)len);
	}

	int setRawIpMode(const char *wwan) override
	{
		char cmd[128];
		char resp[16] = {0};
		snprintf(cmd, sizeof(cmd), "echo Y > /sys/class/net/%s/qmi/raw_ip", wwan);
		return shell_->run(cmd, resp, sizeof(resp));
	}

	int startNetwork(const char *modem, const char *apn) override
	{
		char cmd[512];
		char resp[64] = {0};
		snprintf(cmd, sizeof(cmd),
			 "%s --device=/dev/%s --device-open-proxy "
			 "--wds-start-network=\"ip-type=4,apn=%s\" --client-no-release-cid",
			 config_.qmicli_bin, modem, apn);
		return shell_->run(cmd, resp, sizeof(resp));
	}

private:
	Config config_;
	IShellCommand *shell_;
};

std::unique_ptr<IModemBackend> create_modem_backend_linux(const Config &config,
							  IShellCommand *shell)
{
	return std::make_unique<ModemBackendLinux>(config, shell);
}

} // namespace platform
