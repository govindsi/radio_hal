#include <sys/ipc.h>
#include <sys/msg.h>
#include "../../inc/radio_hal.h"
#include "debug.h"
#include <cerrno>

static key_t keys[RADIO_MAX] = {10001,
								10002,
								10003,
								10004};

int radio_hal_msg_queue_init(enum radio_type radio) {
	return msgget(keys[radio], 0666 | IPC_CREAT);
}

int radio_hal_msg_queue_destroy(enum radio_type radio, int msg_id) {
	return msgctl(msg_id, IPC_RMID, nullptr);
}

static size_t radio_hal_msg_payload_size(const struct radio_hal_msg_buffer *msg)
{
	return sizeof(*msg) - sizeof(msg->mtype);
}

int radio_hal_msg_recv(struct radio_hal_msg_buffer *msg, int msg_id, enum radio_type radio) {
	long msgtyp = 0x80000000 | radio;
	int msgflg = 0;
	const size_t payload_size = radio_hal_msg_payload_size(msg);

	if (msgrcv(msg_id, msg, payload_size, msgtyp, msgflg) == -1) {
		if (errno != ENOMSG) {
			hal_err(HAL_DBG_COMMON, "msgrcv error %d\n", errno);
			return errno;
		}
	}
	return 0;
}

int radio_hal_msg_send(struct radio_hal_msg_buffer *msg, int msg_id, enum radio_type radio) {
	msg->mtype = 0x80000000 | radio;
	const size_t payload_size = radio_hal_msg_payload_size(msg);

	if (msgsnd(msg_id, msg, payload_size, IPC_NOWAIT) == -1) {
		hal_err(HAL_DBG_COMMON, "msgsnd error\n");
		return errno;
	}
	return 0;
}
