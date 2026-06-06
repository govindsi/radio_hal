#include <cerrno>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ipc.h>
#include <sys/msg.h>

#include "../../inc/radio_ipc.hpp"
#include "../../inc/debug.h"

namespace {

constexpr key_t kMsgQueueKeys[RADIO_MAX] = {10001, 10002, 10003, 10004};

} // namespace

int SysvMsgQueue::open(radio_type radio)
{
	if (radio < 0 || radio >= RADIO_MAX)
		return -1;
	return msgget(kMsgQueueKeys[radio], 0666 | IPC_CREAT);
}

int SysvMsgQueue::close(int queue_id)
{
	if (queue_id < 0)
		return -1;
	return msgctl(queue_id, IPC_RMID, nullptr);
}

int SysvMsgQueue::recv(int queue_id, RadioEvent &event, radio_type radio)
{
	const long msgtyp = 0x80000000L | radio;
	const size_t payload_size = radio_event_payload_size();

	if (msgrcv(queue_id, &event, payload_size, msgtyp, 0) == -1) {
		if (errno != ENOMSG) {
			hal_err(HAL_DBG_COMMON, "msgrcv error %d\n", errno);
			return errno;
		}
	}
	return 0;
}

int SysvMsgQueue::send(int queue_id, const RadioEvent &event, radio_type radio)
{
	RadioEvent outgoing = event;
	outgoing.mtype = 0x80000000L | radio;
	const size_t payload_size = radio_event_payload_size();

	if (msgsnd(queue_id, &outgoing, payload_size, IPC_NOWAIT) == -1) {
		hal_err(HAL_DBG_COMMON, "msgsnd error\n");
		return errno;
	}
	return 0;
}

EventPipe::EventPipe() : fds_{-1, -1} {}

EventPipe::~EventPipe()
{
	close();
}

int EventPipe::open()
{
	if (fds_[0] >= 0 || fds_[1] >= 0)
		return 0;

	if (pipe(fds_) != 0)
		return -1;

	return 0;
}

void EventPipe::close()
{
	if (fds_[0] >= 0) {
		::close(fds_[0]);
		fds_[0] = -1;
	}
	if (fds_[1] >= 0) {
		::close(fds_[1]);
		fds_[1] = -1;
	}
}

ssize_t EventPipe::write(const RadioEvent &event)
{
	if (fds_[1] < 0)
		return -1;

	const int flags = fcntl(fds_[1], F_GETFL);
	if (flags >= 0)
		fcntl(fds_[1], F_SETFL, flags | O_NONBLOCK);

	return ::write(fds_[1], &event, sizeof(event));
}

ssize_t EventPipe::read(RadioEvent &event)
{
	if (fds_[0] < 0)
		return -1;

	return ::read(fds_[0], &event, sizeof(event));
}
