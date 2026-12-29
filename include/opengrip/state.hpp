// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  state.hpp
	@brief Saved entries and live objects of an applied effect.
*/
#pragma once

#include <opengrip/effect.hpp>

#include <mutex>

namespace opengrip {
inline namespace v0 {

namespace detail {

class StateEntryBase : public Part {
public:
	explicit StateEntryBase(std::string key) : key_(std::move(key)) {}
	const std::string& key() const { return key_; }

private:
	std::string key_;
};

}  // namespace detail

/*! A saved entry of an applied effect. It is read and written with `value` and `set`, as a parameter is. */
template <Saved T>
class StateEntry : public detail::StateEntryBase {
public:
	using Value = T;
	using StateEntryBase::StateEntryBase;
};

/*! One object for each applied effect, made at its first use. The framework can drop it at any time and make it
    again. */
template <typename T>
class PerEffect : public Part {
public:
	explicit PerEffect(std::function<std::shared_ptr<T>()> make) : make_(std::move(make)) {}
	/*! Safe on several threads. `T` guards its own members. */
	std::shared_ptr<T> of(const EffectId& effect) const
	{
		const std::lock_guard lock(mutex_);
		std::shared_ptr<T>& object = objects_[effect];
		if (object == nullptr) {
			object = make_();
		}
		return object;
	}
	void renamed(const EffectId& from, const EffectId& to) const override
	{
		const std::lock_guard lock(mutex_);
		if (auto object = objects_.extract(from)) {
			object.key() = to;
			objects_.insert(std::move(object));
		}
	}
	void ended(const EffectId& effect) const override
	{
		// Declared before the lock, so the object ends after it.
		std::shared_ptr<T> last;
		const std::lock_guard lock(mutex_);
		if (const auto found = objects_.find(effect); found != objects_.end()) {
			last = std::move(found->second);
			objects_.erase(found);
		}
	}

private:
	std::function<std::shared_ptr<T>()> make_;
	mutable std::mutex mutex_;
	mutable std::map<EffectId, std::shared_ptr<T>> objects_;
};

}  // namespace v0
}  // namespace opengrip
