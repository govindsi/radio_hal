#ifndef STATE_MACHINE_HPP
#define STATE_MACHINE_HPP

#include <functional>
#include <utility>
#include <vector>

template <typename State, typename Event, typename Handler>
class StateMachine {
public:
	void on(State state, Event event, Handler handler)
	{
		transitions_.push_back(Transition{state, event, std::move(handler)});
	}

	template <typename... Args>
	bool dispatch(State &state, Event event, Args &&...args) const
	{
		for (const auto &transition : transitions_) {
			if (transition.state == state && transition.event == event) {
				state = transition.handler(std::forward<Args>(args)...);
				return true;
			}
		}
		return false;
	}

private:
	struct Transition {
		State state;
		Event event;
		Handler handler;
	};

	std::vector<Transition> transitions_;
};

#endif
