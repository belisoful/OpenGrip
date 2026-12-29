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
	live_[id].push_back({&effect, std::make_shared<Turn>()});
}

bool LiveEffects::remove(AppliedEffect& effect, const EffectId& id)
{
	// They outlive the lock, because an author's captured objects end with them.
	std::vector<detail::PostedChange> waiting;
	std::deque<detail::PostedChange> next;
	std::unique_lock lock(mutex_);
	const auto found = live_.find(id);
	if (found == live_.end()) {
		return false;
	}
	const auto entry = std::find_if(found->second.begin(), found->second.end(), [&](const Entry& e) { return e.effect == &effect; });
	if (entry == found->second.end()) {
		return false;
	}
	const std::shared_ptr<Turn> turn = entry->turn;
	found->second.erase(entry);
	const bool last = found->second.empty();
	if (last) {
		live_.erase(found);
		if (const auto left = waiting_.find(id); left != waiting_.end()) {
			waiting = std::move(left->second);
			waiting_.erase(left);
		}
	}
	turn->removed = true;
	next.swap(turn->next);
	// A change can remove its own effect, and then its thread must not wait for itself.
	ended_.wait(lock, [&] { return !turn->runner || *turn->runner == std::this_thread::get_id(); });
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
	const std::thread::id self = std::this_thread::get_id();
	std::unique_lock lock(mutex_);
	const auto found = live_.find(id);
	if (found == live_.end() || found->second.empty()) {
		return Posted::Gone;
	}
	const Entry entry = found->second.front();
	if (!entry.effect->writesAnyTime()) {
		waiting_[id].push_back(std::move(change));
		return Posted::Waiting;
	}
	Turn& turn = *entry.turn;
	if (turn.runner == self) {
		// A change that posts another one.
		lock.unlock();
		entry.effect->run(change);
		return Posted::Ran;
	}
	turn.next.push_back(std::move(change));
	if (turn.runner) {
		return Posted::Ran;
	}
	turn.runner = self;
	while (!turn.removed && !turn.next.empty()) {
		detail::PostedChange one = std::move(turn.next.front());
		turn.next.pop_front();
		lock.unlock();
		// Nothing may leave the loop, or `remove` would wait for ever.
		static_cast<void>(detail::guarded([&] { return entry.effect->run(one), Error::none(); }));
		one = nullptr;
		lock.lock();
	}
	turn.runner.reset();
	ended_.notify_all();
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
