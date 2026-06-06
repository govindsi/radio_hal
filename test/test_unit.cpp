#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "radio_hal.h"
#include "iradio_hal.hpp"
#include "radio_hal_yaml.h"
#include "radio_hal_factory.hpp"
#include "state_machine.hpp"
#include "wifi_hal.h"

static int tests_run;
static int tests_failed;

#define RUN_TEST(fn) do { \
	printf("  %s ... ", #fn); \
	fflush(stdout); \
	++tests_run; \
	if (fn()) { \
		printf("FAIL\n"); \
		++tests_failed; \
	} else { \
		printf("ok\n"); \
	} \
} while (0)

#define EXPECT_TRUE(cond) do { \
	if (!(cond)) { \
		fprintf(stderr, "    expected true at %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		return 1; \
	} \
} while (0)

#define EXPECT_EQ_STR(a, b) do { \
	if (strcmp((a), (b)) != 0) { \
		fprintf(stderr, "    expected \"%s\", got \"%s\" at %s:%d\n", \
			(b), (a), __FILE__, __LINE__); \
		return 1; \
	} \
} while (0)

static int test_yaml_wifi_configs()
{
	std::unique_ptr<radio_context> ctx = std::make_unique<radio_context>();

	for (int i = 0; i < WIFI_RADIO_MAX; ++i)
		ctx->wifi_configs[i] = std::make_unique<wifi_config>();

	char path[] = "wifi_example_0.yaml";
	EXPECT_TRUE(radio_hal_yaml_config(ctx.get(), path, RADIO_WIFI) == 0);
	EXPECT_TRUE(ctx->wifi_configs[0]->debug);
	EXPECT_EQ_STR(ctx->wifi_configs[0]->ssid, "gold");
	EXPECT_EQ_STR(ctx->wifi_configs[0]->key, "1234567890");
	EXPECT_EQ_STR(ctx->wifi_configs[0]->enc, "SAE");
	EXPECT_EQ_STR(ctx->wifi_configs[0]->country, "FI");
	EXPECT_EQ_STR(ctx->wifi_configs[0]->freq, "2412");
	EXPECT_EQ_STR(ctx->wifi_configs[0]->mode, "mesh");
	EXPECT_TRUE(ctx->wifi_configs[0]->mesh_fwding == 1);

	return 0;
}

static int test_yaml_modem_cfg()
{
	std::unique_ptr<radio_context> ctx = std::make_unique<radio_context>();
	ctx->modem_cfg = std::make_unique<modem_config>();

	char path[] = "modem_example.yaml";
	EXPECT_TRUE(radio_hal_yaml_config(ctx.get(), path, RADIO_MODEM) == 0);
	EXPECT_EQ_STR(ctx->modem_cfg->apn, "internet");
	EXPECT_EQ_STR(ctx->modem_cfg->pin, "1234");
	EXPECT_EQ_STR(ctx->modem_cfg->at_serial, "/dev/ttyUSB2");

	return 0;
}

static int test_yaml_invalid_path()
{
	std::unique_ptr<radio_context> ctx = std::make_unique<radio_context>();
	ctx->wifi_configs[0] = std::make_unique<wifi_config>();

	char path[] = "missing_wifi_example.yaml";
	EXPECT_TRUE(radio_hal_yaml_config(ctx.get(), path, RADIO_WIFI) < 0);

	return 0;
}

static int test_msg_queue_roundtrip()
{
	const int msg_id = radio_hal_msg_queue_init(RADIO_WIFI);
	EXPECT_TRUE(msg_id >= 0);

	struct radio_hal_msg_buffer sent = {};
	sent.sender = RADIO_WIFI;
	sent.event = 42;
	strncpy(sent.mtext, "unit-test", sizeof(sent.mtext) - 1);

	EXPECT_TRUE(radio_hal_msg_send(&sent, msg_id, RADIO_WIFI) == 0);

	struct radio_hal_msg_buffer received = {};
	EXPECT_TRUE(radio_hal_msg_recv(&received, msg_id, RADIO_WIFI) == 0);
	EXPECT_TRUE(received.event == 42);
	EXPECT_EQ_STR(received.mtext, "unit-test");

	EXPECT_TRUE(radio_hal_msg_queue_destroy(RADIO_WIFI, msg_id) == 0);
	return 0;
}

static int test_attach_stub_radios()
{
	radio_context *bt = radio_hal_attach(RADIO_BT);
	EXPECT_TRUE(bt != nullptr);
	EXPECT_TRUE(radio_hal_iface(bt) != nullptr);
	EXPECT_TRUE(radio_hal_iface(bt)->open(bt, RADIO_BT) != 0);
	EXPECT_TRUE(radio_hal_dettach(bt, RADIO_BT) == 0);

	radio_context *z = radio_hal_attach(RADIO_15_4);
	EXPECT_TRUE(z != nullptr);
	EXPECT_TRUE(radio_hal_iface(z) != nullptr);
	EXPECT_TRUE(radio_hal_iface(z)->open(z, RADIO_15_4) != 0);
	EXPECT_TRUE(radio_hal_dettach(z, RADIO_15_4) == 0);
	return 0;
}

static int test_hal_factory_registry()
{
	EXPECT_TRUE(radio_hal_is_registered(RADIO_WIFI));
	EXPECT_TRUE(radio_hal_is_registered(RADIO_MODEM));
	EXPECT_TRUE(radio_hal_is_registered(RADIO_BT));
	EXPECT_TRUE(radio_hal_is_registered(RADIO_15_4));
	return 0;
}

static int test_state_machine_dispatch()
{
	enum class TestState { Idle, Active, Done };
	enum class TestEvent { Start, Stop };

	StateMachine<TestState, TestEvent,
		     std::function<TestState()>> sm;
	sm.on(TestState::Idle, TestEvent::Start, [] { return TestState::Active; });
	sm.on(TestState::Active, TestEvent::Stop, [] { return TestState::Done; });

	TestState state = TestState::Idle;
	EXPECT_TRUE(sm.dispatch(state, TestEvent::Start));
	EXPECT_TRUE(state == TestState::Active);
	EXPECT_TRUE(sm.dispatch(state, TestEvent::Stop));
	EXPECT_TRUE(state == TestState::Done);
	EXPECT_TRUE(!sm.dispatch(state, TestEvent::Start));
	return 0;
}

int main()
{
	printf("radio_hal unit tests\n");

	RUN_TEST(test_yaml_wifi_configs);
	RUN_TEST(test_yaml_modem_cfg);
	RUN_TEST(test_yaml_invalid_path);
	RUN_TEST(test_msg_queue_roundtrip);
	RUN_TEST(test_attach_stub_radios);
	RUN_TEST(test_hal_factory_registry);
	RUN_TEST(test_state_machine_dispatch);

	printf("\n%d test(s), %d failure(s)\n", tests_run, tests_failed);
	return tests_failed ? 1 : 0;
}
