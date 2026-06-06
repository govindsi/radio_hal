#ifndef RADIO_EVENT_HPP
#define RADIO_EVENT_HPP

#include "radio_hal.h"

struct RadioEvent {
	long mtype;
	radio_type sender;
	int event;
	char mtext[100];
};

static inline size_t radio_event_payload_size()
{
	return sizeof(RadioEvent) - sizeof(RadioEvent::mtype);
}

#endif
