#include "../../inc/radio_event.hpp"
#include "../../inc/radio_ipc.hpp"
#include "../../inc/radio_hal.h"

static_assert(sizeof(RadioEvent) == sizeof(radio_hal_msg_buffer),
	      "RadioEvent must match radio_hal_msg_buffer layout");

int radio_hal_msg_queue_init(enum radio_type radio)
{
	return SysvMsgQueue::open(radio);
}

int radio_hal_msg_queue_destroy(enum radio_type radio, int msg_id)
{
	(void)radio;
	return SysvMsgQueue::close(msg_id);
}

int radio_hal_msg_recv(struct radio_hal_msg_buffer *msg, int msg_id, enum radio_type radio)
{
	RadioEvent event = {};
	const int ret = SysvMsgQueue::recv(msg_id, event, radio);
	*msg = *reinterpret_cast<const radio_hal_msg_buffer *>(&event);
	return ret;
}

int radio_hal_msg_send(struct radio_hal_msg_buffer *msg, int msg_id, enum radio_type radio)
{
	return SysvMsgQueue::send(msg_id, *reinterpret_cast<const RadioEvent *>(msg), radio);
}
