// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  prepare.hpp
	@brief What a render reads and yields.
*/
#pragma once

#include <opengrip/analysis.hpp>
#include <opengrip/kernel.hpp>

namespace opengrip {
inline namespace v0 {

struct Request {
	std::optional<Rect> area{};  /*!< Without one: the part of the output the host wants. */
	std::optional<Time> time{};  /*!< Without one: the time of the render. */
	ImageParam from{};           /*!< Without one: the effect's own input. */
};

namespace detail {

/*! One image that a render reads. */
struct PlannedInput {
	/*! An image parameter, or 0 for the effect's own input. The incoming image of a transition is `kNextImageId`. */
	ParameterId from{0};
	Time time;
	Rect area;
	friend bool operator==(const PlannedInput&, const PlannedInput&) = default;
};

/*! What `prepare` answered. */
struct Plan {
	std::map<Input, PlannedInput> inputs;
	Rect output;
	std::optional<Input> passThrough;
	Bytes dependsOn;
	std::map<const void*, std::shared_ptr<const void>> kept;
	std::map<const void*, std::function<std::shared_ptr<const void>()>> later;
	/*! The first rule the hook broke. */
	std::string mistake;

	/*! Runs what `keepLater` was given, at the start of a render. */
	void finish();
	/*! Whether two answers name the same images and areas. */
	bool sameAs(const Plan& other) const;
};

/*! What only `prepare` asks of the host. */
class AreaSource {
public:
	virtual ~AreaSource() = default;
	/*! What an image covers. Nothing for a parameter without an image. */
	virtual std::optional<Rect> area(ParameterId from, Time time) const = 0;
};

}  // namespace detail

class Prepare {
public:
	Prepare(const detail::Context& context, const EffectDescriptor& effect, const detail::AreaSource& areas, detail::Plan& plan);

	template <Readable Handle>
	typename Handle::Value value(const Handle& handle) const { return detail::readValue(*context_, handle); }
	template <Readable Handle>
	typename Handle::Value valueAt(const Handle& handle, Time time) const { return detail::readValue(*context_, handle, time); }
	Records records(const Analysis& analysis) const { return Records(context_->reader->records(analysis.key())); }
	/*! 0 to 1, in a transition. */
	double progress() const { return context_->moment.progress; }

	Time time() const { return context_->moment.time; }
	std::int64_t frameIndex() const { return context_->moment.frameIndex; }
	/*! Nothing where the host does not tell, as Premiere Pro's GPU path. */
	std::optional<Clip> clip() const { return context_->moment.clip; }
	Size size() const { return context_->moment.size; }
	Point scale() const { return context_->moment.scale; }
	bool draft() const { return context_->moment.draft; }
	/*! The part of the output the host wants now. */
	Rect requested() const { return context_->moment.requested; }
	const EffectId& effectId() const { return context_->moment.effectId; }
	const Host& host() const { return *context_->moment.host; }

	/*! A second request for the same input replaces the first. */
	void request(Input input, const Request& request = {});
	void release(Input input) { plan_->inputs.erase(input); }
	/*! What a requested image covers. Nothing while the host does not know it. */
	std::optional<Rect> areaOf(Input input) const;
	/*! What the picture covers. It must not depend on `requested`. */
	void output(const Rect& area);
	/*! The picture is this input, unchanged. `render` does not run where the host can take it. */
	void passThrough(Input input);

	/*! Keeps a value for the render, one for each type. */
	template <typename T>
	void keep(T value) { plan_->kept[detail::typeKey<T>()] = std::make_shared<const T>(std::move(value)); }
	/*! Keeps what `make` returns. It runs once, and only when a render follows. */
	template <typename T, typename Make>
	void keepLater(Make make)
	{
		plan_->later[detail::typeKey<T>()] = [make = std::move(make)]() -> std::shared_ptr<const void> { return std::make_shared<const T>(make()); };
	}
	/*! The picture also depends on these bytes, such as the date of a file. */
	void dependsOn(std::span<const std::uint8_t> bytes) { plan_->dependsOn.insert(plan_->dependsOn.end(), bytes.begin(), bytes.end()); }

private:
	void mistake(const std::string& text);
	const detail::Context* context_;
	const EffectDescriptor* effect_;
	const detail::AreaSource* areas_;
	detail::Plan* plan_;
};

}  // namespace v0
}  // namespace opengrip
