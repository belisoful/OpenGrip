// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  LiveEffects.hpp
	@brief The applied effects of this bundle by their identifiers, for `postChange`.
*/
#pragma once

#include "AppliedEffect.hpp"

namespace opengrip {
inline namespace v0 {
namespace ofx {

class LiveEffects {
public:
	static LiveEffects& shared();

	void add(AppliedEffect& effect, const EffectId& id);
	/*! Waits for a posted change that runs. True when no other instance has the identifier. */
	bool remove(AppliedEffect& effect, const EffectId& id);
	/*! The instances with the identifier. A duplicate shares it. */
	std::size_t count(const EffectId& id) const;
	void rename(AppliedEffect& effect, const EffectId& from, const EffectId& to);
	Posted post(const EffectId& id, detail::PostedChange change);
	std::vector<detail::PostedChange> takeWaiting(const EffectId& id);

private:
	struct Entry {
		AppliedEffect* effect{nullptr};
		/*! Held while a posted change runs, so that the instance stays. The same thread can take it again. */
		std::shared_ptr<std::recursive_mutex> use;
	};
	mutable std::mutex mutex_;
	std::map<EffectId, std::vector<Entry>> live_;
	std::map<EffectId, std::vector<detail::PostedChange>> waiting_;
};

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
