// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  LiveEffects.hpp
	@brief The applied effects of this bundle by their identifiers, for `postChange`.
*/
#pragma once

#include "AppliedEffect.hpp"

#include <condition_variable>
#include <deque>
#include <thread>

namespace opengrip {
inline namespace v0 {
namespace ofx {

class LiveEffects {
public:
	static LiveEffects& shared();

	void add(AppliedEffect& effect, const EffectId& id);
	/*! Waits for a posted change that runs on another thread. True when no other instance has the identifier. */
	bool remove(AppliedEffect& effect, const EffectId& id);
	/*! The instances with the identifier. A duplicate shares it. */
	std::size_t count(const EffectId& id) const;
	void rename(AppliedEffect& effect, const EffectId& from, const EffectId& to);
	/*! Runs the change now, or right after the one that another thread runs on the instance.
	    @discussion It never waits for that thread, which can be inside the host and need the calling one. */
	Posted post(const EffectId& id, detail::PostedChange change);
	std::vector<detail::PostedChange> takeWaiting(const EffectId& id);

private:
	/*! The posted changes of one instance. `mutex_` guards it, and nobody holds that while a change runs. */
	struct Turn {
		/*! The thread that runs the changes. */
		std::optional<std::thread::id> runner;
		std::deque<detail::PostedChange> next;
		bool removed{false};
	};
	struct Entry {
		AppliedEffect* effect{nullptr};
		std::shared_ptr<Turn> turn;
	};
	mutable std::mutex mutex_;
	std::condition_variable ended_;
	std::map<EffectId, std::vector<Entry>> live_;
	std::map<EffectId, std::vector<detail::PostedChange>> waiting_;
};

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
