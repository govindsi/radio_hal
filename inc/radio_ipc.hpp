#ifndef RADIO_IPC_HPP
#define RADIO_IPC_HPP

#include <sys/types.h>

#include "radio_event.hpp"

class SysvMsgQueue {
public:
	static int open(radio_type radio);
	static int close(int queue_id);
	static int send(int queue_id, const RadioEvent &event, radio_type radio);
	static int recv(int queue_id, RadioEvent &event, radio_type radio);
};

class EventPipe {
public:
	EventPipe();
	~EventPipe();

	EventPipe(const EventPipe &) = delete;
	EventPipe &operator=(const EventPipe &) = delete;

	int open();
	void close();
	ssize_t write(const RadioEvent &event);
	ssize_t read(RadioEvent &event);

private:
	int fds_[2];
};

#endif
