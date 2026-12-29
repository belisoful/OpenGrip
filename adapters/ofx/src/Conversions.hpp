// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  Conversions.hpp
	@brief Positions, times, values, and errors between OpenGrip and OpenFX.
*/
#pragma once

#include <opengrip/detail/model.hpp>

#include <ofxgrip/ofx/effect/ImageEffect.hpp>

namespace opengrip {
inline namespace v0 {
namespace ofx {

namespace grip = ::ofxgrip;

/*! Where an applied effect stands in the host's plane and on its timeline.
    @discussion A position of OpenGrip counts from the lower left corner of the effect's own input, and a time from the
    input's first frame. OpenFX counts both from the project's. */
struct Stage {
	Point origin;
	Size size;
	Rate rate;
	/*! The host's time of the first frame. */
	double start{0};
	std::optional<Clip> clip;

	/*! `region` is what the effect's own input covers, or nothing. `ownClip` is null for a generator. */
	static Stage of(const grip::RenderInfo& info, const grip::ClipTiming* ownClip, std::pair<double, double> timeline, const std::optional<grip::RectD>& region);

	Time timeOf(double hostTime) const { return Time::ofFrames(hostTime - start, rate); }
	double hostTime(Time time) const;
	Point in(const grip::Point2D& p) const { return {p.x - origin.x, p.y - origin.y}; }
	grip::Point2D out(Point p) const { return {p.x + origin.x, p.y + origin.y}; }
	Rect in(const grip::RectD& r) const { return {r.x1 - origin.x, r.y1 - origin.y, r.x2 - origin.x, r.y2 - origin.y}; }
	grip::RectD out(const Rect& r) const { return {r.x1 + origin.x, r.y1 + origin.y, r.x2 + origin.x, r.y2 + origin.y}; }

	Bytes encode() const;
	static std::optional<Stage> decode(std::span<const std::uint8_t> bytes);
};

/*! The frames in a second that a host's number stands for. */
Rate exactRate(double framesPerSecond);

/*! Whether OpenFX holds a value for the parameter. */
bool hasValue(const detail::ParamSpec& spec);
/*! Whether the value is bytes that only an editor of the plug-in shows. */
bool hasEditor(const detail::ParamSpec& spec);
/*! Whether a button opens a window for the parameter: an editor, or a view of the effect. */
bool opensWindow(const detail::ParamSpec& spec);
/*! The OpenFX name of what the user sees of the parameter: itself, or the button of its window. Empty for a value that
    nothing shows. */
std::string shownName(const detail::ParamSpec& spec);
/*! The parameter whose window a button opens, or null. */
const detail::ParamSpec* windowOf(const detail::ParamTable& table, std::string_view button);
detail::Stored toStored(const detail::ParamSpec& spec, const grip::Value& value, const Stage& stage);
grip::Value fromStored(const detail::ParamSpec& spec, const detail::Stored& value, const Stage& stage);
/*! A default of `ParamSpec`, where a point is a fraction of the image. */
detail::Stored placedDefault(const detail::Stored& value, const Stage& stage);
void declareParameter(grip::ContextDescriptor& context, const detail::ParamSpec& spec, const detail::ParamTable& table);

grip::Error toHost(const Error& error);

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
