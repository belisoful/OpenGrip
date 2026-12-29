// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  changes.hpp
	@brief The parameters outside a render: reads, writes, and how they look.
*/
#pragma once

#include <opengrip/effect.hpp>

namespace opengrip {
inline namespace v0 {

/*! The parameters outside a render, at the host's current time. */
class Values {
public:
	explicit Values(const detail::Context& context) : context_(&context) {}
	template <Readable Handle>
	typename Handle::Value value(const Handle& handle) const { return detail::readValue(*context_, handle); }
	template <typename Handle>
	std::vector<Time> keyTimes(const Handle& handle) const { return context_->reader->keyTimes(context_->spec(handle.id)); }
	Time time() const { return context_->moment.time; }
	std::optional<Clip> clip() const { return context_->moment.clip; }
	Size size() const { return context_->moment.size; }
	const EffectId& effectId() const { return context_->moment.effectId; }
	const Host& host() const { return *context_->moment.host; }

protected:
	const detail::Context& context() const { return *context_; }

private:
	const detail::Context* context_;
};

class Writer : public Values {
public:
	Writer(const detail::Context& context, detail::Access& access) : Values(context), access_(&access) {}
	/*! A menu takes a key. A number is brought into its range. */
	template <Readable Handle>
	Error set(const Handle& handle, const std::type_identity_t<typename Handle::Value>& value) { return detail::writeValue(context(), *access_, handle, value); }
	/*! Replaces every keyframe. Without any, the parameter has none afterwards. */
	template <Readable Handle>
	Error setKeys(const Handle& handle, const std::vector<std::pair<Time, std::type_identity_t<typename Handle::Value>>>& keys)
	{
		const detail::ParamSpec& spec = context().spec(handle.id);
		std::vector<std::pair<Time, detail::Stored>> stored;
		for (const auto& [time, value] : keys) {
			std::optional<detail::Stored> one = detail::storeAs<Handle>(value, spec);
			if (!one) {
				return Error::make(ErrorCode::InvalidValue, "The menu has no such entry.", spec.key);
			}
			stored.emplace_back(time, *std::move(one));
		}
		return writeKeys(spec, std::move(stored));
	}

protected:
	detail::Access& access() const { return *access_; }

private:
	Error writeKeys(const detail::ParamSpec& spec, std::vector<std::pair<Time, detail::Stored>> keys);
	detail::Access* access_;
};

/*! What the user did. */
class Change : public Writer {
public:
	Change(const detail::Context& context, detail::Access& access, ParameterId changed) : Writer(context, access), changed_(changed) {}
	template <typename Handle>
	bool is(const Handle& handle) const { return handle.id == changed_; }
	/*! Returns before the analysis has ended on some hosts (section 10 of `Docs/API.md`). */
	Error startAnalysis(const Analysis& analysis, const AnalysisRange& range);
	Error startAnalysis(const Analysis& analysis);
	/*! Shows a text after the hook. */
	void message(std::string text) { access().message(text); }
	/*! Nothing when the user cancels. */
	std::optional<RGB> pickColor(std::string title, RGB start) { return access().pickColor(title, start); }
	Error movePlayhead(Time time);

private:
	ParameterId changed_;
};

/*! Changes how parameters look. */
class Panel : public Values {
public:
	Panel(const detail::Context& context, detail::Access& access) : Values(context), access_(&access) {}
	template <typename Handle>
	void show(const Handle& handle, bool on) { access_->show(context().spec(handle.id), on); }
	template <typename Handle>
	void enable(const Handle& handle, bool on) { access_->enable(context().spec(handle.id), on); }
	template <typename Handle>
	void rename(const Handle& handle, std::string name) { access_->rename(context().spec(handle.id), name); }
	/*! Other names for the rows of a menu, and no more rows than it declares. A row goes by its key. */
	void entries(const ChoiceParam& choice, std::vector<ChoiceEntry> entries);

private:
	detail::Access* access_;
};

/*! The values of a project from an older schema. */
class Upgrade {
public:
	using Written = std::map<ParameterId, detail::Stored>;
	Upgrade(const detail::Context& context, std::optional<Time> at, Written& written) : context_(&context), at_(at), written_(&written) {}
	/*! The old value, also after `set`. */
	template <Readable Handle>
	typename Handle::Value value(const Handle& handle) const { return detail::readValue(*context_, handle, at_); }
	template <Readable Handle>
	void set(const Handle& handle, const std::type_identity_t<typename Handle::Value>& value)
	{
		if (std::optional<detail::Stored> stored = detail::storeAs<Handle>(value, context_->spec(handle.id))) {
			(*written_)[handle.id] = *std::move(stored);
		}
	}

private:
	const detail::Context* context_;
	std::optional<Time> at_;
	Written* written_;
};

enum class Posted {
	Ran,      /*!< Or it runs right after the change that another thread runs now. */
	Waiting,  /*!< Until the user's next change of the effect. It is lost when the project closes first. */
	Gone,     /*!< The effect no longer exists. A host that does not tell gives `Waiting`. */
};
/*! Runs a change from any thread, for a window or a companion application. */
Posted postChange(const EffectId& effect, std::function<Error(Writer&)> change);

namespace detail {

using PostedChange = std::function<Error(Writer&)>;
/*! The adapter's `postChange`. */
void setPoster(std::function<Posted(const EffectId&, PostedChange)> poster);

}  // namespace detail

}  // namespace v0
}  // namespace opengrip
