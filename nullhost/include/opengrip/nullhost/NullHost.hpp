// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  NullHost.hpp
	@brief A host in memory. It calls an effect's hooks in order and reports each rule the effect breaks.

	It runs on every platform and needs no application. Kernels do not run in it: it checks their keys, and the
	picture is the kernel's first source.
*/
#pragma once

#include <opengrip/detail/memory.hpp>
#include <opengrip/detail/model.hpp>

namespace opengrip::nullhost {

/*! The color of a position in a frame of the clip, with the alpha that the effect states. */
using Scene = std::function<Pixel(Point position, std::int64_t frame)>;
/*! Smooth colors that move from frame to frame, opaque. */
Pixel ramp(Point position, std::int64_t frame);

struct Options {
	Size size{64, 36};
	Clip clip{{2, 1}, {24, 1}};
	std::set<Capability> capabilities{Capability::HostTransition, Capability::Keyframes, Capability::WritesAnyTime, Capability::AnalysisFrames, Capability::DisabledState, Capability::ChangedEntries, Capability::PlayheadMoves, Capability::Overlays};
	/*! The schema of the opened project. 0 is the effect's own. */
	int schema{0};
};

/*! What the host asks for. */
struct Question {
	Time time{};
	Point scale{1, 1};
	/*! Without one: the whole output. */
	std::optional<Rect> requested{};
	double progress{0};
	bool draft{false};
};

struct Answer {
	Error error{Error::none()};
	detail::Plan plan;
	/*! Empty after an error. */
	Image image;
};

/*! One applied effect. */
class NullHost {
public:
	explicit NullHost(std::unique_ptr<Effect> effect, Options options = {});
	~NullHost();
	NullHost(const NullHost&) = delete;
	NullHost& operator=(const NullHost&) = delete;

	const detail::EffectModel& model() const { return model_; }
	const EffectId& id() const { return id_; }

	// ---- the project
	/*! The effect's own input, the incoming one, or that of an image parameter. An empty scene takes it away. */
	void setInput(Scene scene) { scenes_[0] = std::move(scene); }
	void setNext(Scene scene) { scenes_[kNextImageId] = std::move(scene); }
	void setImage(const ImageParam& param, Scene scene) { scenes_[param.id] = std::move(scene); }
	/*! What the user does with a control: the value changes, and the effect's hooks follow. */
	template <Readable Handle>
	Error set(const Handle& handle, const std::type_identity_t<typename Handle::Value>& value)
	{
		const detail::ParamSpec& spec = param(handle.id);
		const std::optional<detail::Stored> stored = detail::storeAs<Handle>(value, spec);
		if (!stored) {
			return Error::make(ErrorCode::InvalidValue, "The menu has no such entry.", spec.key);
		}
		setStored(handle.id, *stored);
		return change(handle.id);
	}
	Error click(const ButtonParam& button) { return change(button.id); }
	/*! A value as the host saved it, without a hook. It need not be one the effect can read. */
	void setStored(ParameterId id, detail::Stored value);
	void setStoredKeys(ParameterId id, std::map<Time, detail::Stored> keys);
	template <Readable Handle>
	typename Handle::Value value(const Handle& handle, Time time = {}) const
	{
		const detail::Context context = contextAt({.time = time});
		return detail::readValue(context, handle, time);
	}
	/*! The saved bytes, under the keys of an adapter. */
	std::map<std::string, Bytes>& state() { return state_; }
	void movePlayhead(Time time) { playhead_ = time; }
	Time playhead() const { return playhead_; }
	/*! Writes the values of an older schema in their new form, as a host that lets the effect write does. */
	Error finishUpgrade();
	/*! What `Panel` did. */
	struct Look {
		bool shown{true}, enabled{true};
		std::string name;
		std::vector<std::string> entries;
	};
	const Look& look(ParameterId id) { return looks_[id]; }
	const std::vector<std::string>& messages() const { return messages_; }

	// ---- the renders
	Answer ask(const Question& question) const;
	Answer render(const Question& question) const;

	// ---- the rules
	/*! Asks and renders in many ways: twice, in parts, on several threads, at half size, and over damaged data. It
	    leaves the project as it was. */
	void check();
	/*! Every rule that the effect broke so far, a line for each. */
	std::vector<std::string> problems() const;

private:
	class Project;
	class Upgraded;
	class Access;
	class Device;
	struct Animated {
		detail::Stored value;
		std::map<Time, detail::Stored> keys;
	};
	const detail::ParamSpec& param(ParameterId id) const;
	detail::Context contextAt(const Question& question) const;
	std::optional<Rect> area(ParameterId from) const;
	Error change(ParameterId id);
	void refresh();
	/*! Its answers follow from the old values, so a new value ends them. */
	void forgetUpgrade();
	void report(const std::string& problem) const;
	void compare(const Question& question, const std::string& when) const;
	void checkPromises() const;
	void checkDamage();
	/*! Each parameter with a view of the effect gets one. */
	void checkViews();

	detail::EffectModel model_;
	Options options_;
	Host host_;
	EffectId id_;
	std::map<ParameterId, Animated> values_;
	std::map<ParameterId, Scene> scenes_;
	std::map<std::string, Bytes> state_;
	std::map<ParameterId, Look> looks_;
	std::vector<std::string> messages_;
	std::vector<detail::PostedChange> waiting_;
	Time playhead_;
	std::unique_ptr<Project> project_;
	/*! The old values of a project from an older schema go through `upgrade`. */
	detail::Context old_;
	std::unique_ptr<Upgraded> upgraded_;
	mutable std::mutex mutex_;
	mutable std::vector<std::string> problems_;
	mutable std::set<std::string> seen_;
	bool quiet_{false};
};

}  // namespace opengrip::nullhost
