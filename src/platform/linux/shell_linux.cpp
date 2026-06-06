#include <cstring>

#include "../../../inc/platform/platform_services.hpp"
#include "../../../inc/debug.h"

namespace platform {

class ShellLinux : public IShellCommand {
public:
	int run(const char *cmd, char *resp_buf, int resp_size) override
	{
		FILE *f;
		char *buf = resp_buf;
		int size = resp_size;
		char *ret;

		if (!cmd || !resp_buf || resp_size <= 0)
			return -1;

		f = popen(cmd, "r");
		if (!f) {
			hal_err(HAL_DBG_COMMON, "shell popen failed: %s\n", cmd);
			return -1;
		}

		while (!feof(f)) {
			*buf = 0;
			const int chunk = size >= 128 ? 128 : size - 1;
			if (chunk <= 0)
				break;

			ret = fgets(buf, chunk, f);
			const int readbytes = (int)strlen(buf);
			if (!readbytes || ret == nullptr)
				break;

			size -= readbytes;
			buf += readbytes;
		}

		pclose(f);
		resp_buf[resp_size - 1] = '\0';
		hal_debug(HAL_DBG_COMMON, "shell cmd:%s resp:%s\n", cmd, resp_buf);
		return 0;
	}
};

std::unique_ptr<IShellCommand> create_shell_linux()
{
	return std::make_unique<ShellLinux>();
}

} // namespace platform
