// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "LiveEffects.hpp"

#include <algorithm>

namespace opengrip {
inline namespace v0 {
namespace ofx {

LiveEffects& LiveEffects::shared()
{
	// It is never destroyed, because a posting thread can outlive the bundle's static objects.
	static LiveEffects& all = *new LiveEffects;
	return all;
}

void LiveEffects::add(AppliedEffect& effect, const EffectId& id)
{
	const std::lock_guard lock(mutex_);
	live_[id].push_back({&effect, std::make_shared<std::recursive_mutex>()});
}

bool LiveEffects::remove(AppliedEffect& effect, const EffectId& id)
{
	std::shared_ptr<std::recursive_mutex> use;
	bool last = false;
	{
		const std::lock_guard lock(mutex_);
		const auto found = live_.find(id);
		if (found == live_.end()) {
			return false;
		}
		const auto entry = std::find_if(found->second.begin(), found->second.end(), [&](const Entry& e) { return e.effect == &effect; });
		if (entry == found->second.end()) {
			return false;
		}
		use = entry->use;
		found->second.erase(entry);
		if (found->second.empty()) {
			live_.erase(found);
			waiting_.erase(id);
			last = true;
		}
	}
	const std::lock_guard ended(*use);
	return last;
}

std::size_t LiveEffects::count(const EffectId& id) const
{
	const std::lock_guard lock(mutex_);
	const auto found = live_.find(id);
	return found != live_.end() ? found->second.size() : 0;
}

void LiveEffects::rename(AppliedEffect& effect, const EffectId& from, const EffectId& to)
{
	const std::lock_guard lock(mutex_);
	std::vector<Entry>& all = live_[from];
	const auto entry = std::find_if(all.begin(), all.end(), [&](const Entry& e) { return e.effect == &effect; });
	if (entry != all.end()) {
		live_[to].push_back(*entry);
		all.erase(entry);
	}
}

Posted LiveEffects::post(const EffectId& id, detail::PostedChange change)
{
	Entry entry;
	std::unique_lock<std::recursive_mutex> use;
	{
		const std::lock_guard lock(mutex_);
		const auto found = live_.find(id);
		if (found == live_.end() || found->second.empty()) {
			return Posted::Gone;
		}
		entry = found->second.front();
		if (!entry.effect->writesAnyTime()) {
			waiting_[id].push_back(std::move(change));
			return Posted::Waiting;
		}
		// Taken under both locks, so `remove` cannot come between.
		use = std::unique_lock(*entry.use);
	}
	entry.effect->run(change);
	return Posted::Ran;
}

std::vector<detail::PostedChange> LiveEffects::takeWaiting(const EffectId& id)
{
	const std::lock_guard lock(mutex_);
	const auto found = waiting_.find(id);
	if (found == waiting_.end()) {
		return {};
	}
	std::vector<detail::PostedChange> changes = std::move(found->second);
	waiting_.erase(found);
	return changes;
}

void installPoster()
{
	detail::setPoster([](const EffectId& id, detail::PostedChange change) { return LiveEffects::shared().post(id, std::move(change)); });
}

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
