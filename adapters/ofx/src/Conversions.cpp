// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "Conversions.hpp"

#include <ofxgrip/core/Plist.hpp>

#include <cmath>

namespace opengrip {
inline namespace v0 {
namespace ofx {

using detail::ParamSpec;
using detail::Stored;

namespace {

/*! A longer range is a host's way to state none. */
constexpr double kLongestRange = 1e8;

bool isRange(double first, double last)
{
	return std::isfinite(first) && std::isfinite(last) && last >= first && last - first < kLongestRange;
}

}  // namespace

Rate exactRate(double framesPerSecond)
{
	if (!(framesPerSecond > 0) || framesPerSecond > 1e6) {
		return {};
	}
	const double whole = std::round(framesPerSecond);
	if (whole > 0 && std::abs(framesPerSecond - whole) < 1e-6) {
		return {static_cast<std::int32_t>(whole), 1};
	}
	// Video runs at 1000/1001 of a whole rate, and a host states two or three decimals of it.
	const double video = std::round(framesPerSecond * 1.001);
	if (video > 0 && std::abs(framesPerSecond - video / 1.001) < 6e-3) {
		return {static_cast<std::int32_t>(video) * 1000, 1001};
	}
	return {static_cast<std::int32_t>(std::max(1L, std::lround(framesPerSecond * 1000))), 1000};
}

Stage Stage::of(const grip::RenderInfo& info, const grip::ClipTiming* ownClip, std::pair<double, double> timeline, const std::optional<grip::RectD>& region)
{
	Stage stage;
	const grip::RectD project{info.projectOffset.x, info.projectOffset.y, info.projectOffset.x + info.projectSize.x, info.projectOffset.y + info.projectSize.y};
	const grip::RectD area = region.value_or(project);
	stage.origin = {area.x1, area.y1};
	stage.size = {area.x2 - area.x1, area.y2 - area.y1};
	stage.rate = exactRate(info.frameRate);

	// The Fusion page states 0 to 0 and no rate for a clip, and the timeline's range stands in (Q-RESOLVE-040).
	const bool stated = ownClip != nullptr && ownClip->connected && isRange(ownClip->first, ownClip->last) && (ownClip->last > ownClip->first || ownClip->frameRate > 0);
	double frames = 0;
	if (stated) {
		stage.start = ownClip->first;
		frames = ownClip->last - ownClip->first + 1;
	} else if (isRange(timeline.first, timeline.second) && timeline.second > timeline.first) {
		stage.start = timeline.first;
		frames = ownClip == nullptr && info.effectDuration > 0 ? info.effectDuration : timeline.second - timeline.first + 1;
	}
	if (frames > 0) {
		stage.clip = Clip{Time::ofFrames(frames, stage.rate), stage.rate};
	}
	return stage;
}

double Stage::hostTime(Time time) const
{
	const double frames = time.frames(rate);
	const double whole = std::round(frames);
	return start + (std::abs(frames - whole) < 1e-6 ? whole : frames);
}

Bytes Stage::encode() const
{
	Bytes bytes;
	ByteWriter out(bytes);
	for (const double number : {origin.x, origin.y, size.width, size.height, start}) {
		out.f64(number);
	}
	out.i32(rate.numerator);
	out.i32(rate.denominator);
	out.u8(clip ? 1 : 0);
	out.i64(clip ? clip->duration.value : 0);
	out.i32(clip ? clip->duration.scale : 1);
	return bytes;
}

std::optional<Stage> Stage::decode(std::span<const std::uint8_t> bytes)
{
	Stage stage;
	ByteReader in(bytes);
	std::uint8_t known = 0;
	Time duration;
	in.f64(stage.origin.x);
	in.f64(stage.origin.y);
	in.f64(stage.size.width);
	in.f64(stage.size.height);
	in.f64(stage.start);
	in.i32(stage.rate.numerator);
	in.i32(stage.rate.denominator);
	in.u8(known);
	in.i64(duration.value);
	in.i32(duration.scale);
	if (known != 0) {
		stage.clip = Clip{duration, stage.rate};
	}
	return in.done() ? std::optional<Stage>(stage) : std::nullopt;
}

bool hasEditor(const ParamSpec& spec)
{
	return spec.kind == ParamKind::CurvesValue || spec.kind == ParamKind::GradientValue || spec.kind == ParamKind::LevelsValue || spec.kind == ParamKind::Custom;
}

bool opensWindow(const ParamSpec& spec)
{
	return spec.kind == ParamKind::Custom ? spec.control.has_value() : spec.kind == ParamKind::ViewRow || hasEditor(spec);
}

std::string shownName(const ParamSpec& spec)
{
	if (!hasEditor(spec)) {
		return spec.key;
	}
	return opensWindow(spec) ? "opengrip_edit_" + spec.key : std::string();
}

const ParamSpec* windowOf(const detail::ParamTable& table, std::string_view button)
{
	const auto found = std::find_if(table.specs().begin(), table.specs().end(), [&](const ParamSpec& spec) { return opensWindow(spec) && shownName(spec) == button; });
	return found != table.specs().end() ? &*found : nullptr;
}

bool hasValue(const ParamSpec& spec)
{
	return spec.kind != ParamKind::Image && spec.kind != ParamKind::Button && spec.kind != ParamKind::ViewRow && spec.kind != ParamKind::Group;
}

Stored toStored(const ParamSpec& spec, const grip::Value& value, const Stage& stage)
{
	if (value.empty()) {
		return {};
	}
	switch (spec.kind) {
	case ParamKind::Number:
	case ParamKind::Percent:
	case ParamKind::Angle:
		return value.toDouble();
	case ParamKind::Integer:
	case ParamKind::Choice:
		return value.toInt();
	case ParamKind::Toggle:
		return value.toBool();
	case ParamKind::Color: {
		const grip::RGB* color = value.tryAs<grip::RGB>();
		return color != nullptr ? Stored(RGB(*color)) : Stored();
	}
	case ParamKind::ColorAlpha: {
		const grip::RGBA* color = value.tryAs<grip::RGBA>();
		return color != nullptr ? Stored(RGBA(*color)) : Stored();
	}
	case ParamKind::Point: {
		const grip::Point2D* point = value.tryAs<grip::Point2D>();
		return point != nullptr ? Stored(stage.in(*point)) : Stored();
	}
	case ParamKind::Point3: {
		const grip::Point3D* point = value.tryAs<grip::Point3D>();
		return point != nullptr ? Stored(Point3{point->x - stage.origin.x, point->y - stage.origin.y, point->z}) : Stored();
	}
	case ParamKind::Text:
	case ParamKind::Font:
		return value.toText();
	case ParamKind::PathValue:
		return grip::detail::paramValueAs<grip::PathData>(value, {}).translated({-stage.origin.x, -stage.origin.y}).encode();
	case ParamKind::CurvesValue:
	case ParamKind::GradientValue:
	case ParamKind::LevelsValue:
	case ParamKind::Custom: {
		Bytes bytes;
		// Damaged text gives bytes that no type reads, so the default stands in and the log says so.
		return grip::base64Decode(value.toText(), bytes) ? bytes : Bytes{};
	}
	default:
		return {};
	}
}

grip::Value fromStored(const ParamSpec& spec, const Stored& value, const Stage& stage)
{
	if (const Bytes* bytes = std::get_if<Bytes>(&value)) {
		if (spec.kind != ParamKind::PathValue) {
			return grip::Value(grip::base64Encode(*bytes));
		}
		grip::PathData path;
		static_cast<void>(grip::PathData::decode(*bytes, path));
		return grip::detail::paramValue(path.translated(stage.out(Point{})));
	}
	return std::visit([&](const auto& v) -> grip::Value {
		using V = std::decay_t<decltype(v)>;
		if constexpr (std::same_as<V, Point>) {
			return grip::Value(stage.out(v));
		} else if constexpr (std::same_as<V, Point3>) {
			return grip::Value(grip::Point3D{v.x + stage.origin.x, v.y + stage.origin.y, v.z});
		} else if constexpr (std::same_as<V, RGB>) {
			return grip::Value(grip::RGB(v));
		} else if constexpr (std::same_as<V, RGBA>) {
			return grip::Value(grip::RGBA(v));
		} else if constexpr (std::same_as<V, std::monostate> || std::same_as<V, Bytes>) {
			return {};
		} else {
			return grip::Value(v);
		}
	}, value);
}

Stored placedDefault(const Stored& value, const Stage& stage)
{
	const Point* fraction = std::get_if<Point>(&value);
	return fraction != nullptr ? Stored(Point{fraction->x * stage.size.width, fraction->y * stage.size.height}) : value;
}

namespace {

template <typename Builder>
void finish(Builder builder, const ParamSpec& spec, const detail::ParamTable& table, bool hidden = false)
{
	builder.id(spec.id).label(spec.name).hint(spec.hint).secret(spec.hidden || hidden);
	if (hasValue(spec)) {
		builder.animates(spec.animates);
	}
	if (const ParamSpec* group = spec.group != 0 ? table.find(spec.group) : nullptr) {
		grip::GroupParam parent;
		parent.name = group->key;
		builder.parent(parent);
	}
}

void setRange(grip::NumericBuilder<double>& builder, const ParamSpec& spec)
{
	if (spec.range) {
		builder.range(spec.range->first, spec.range->second);
	}
	if (const auto& slider = spec.slider ? spec.slider : spec.range) {
		builder.displayRange(slider->first, slider->second);
	}
	if (spec.decimals) {
		builder.digits(*spec.decimals).increment(std::pow(10, -*spec.decimals));
	}
}

}  // namespace

void declareParameter(grip::ContextDescriptor& context, const ParamSpec& spec, const detail::ParamTable& table)
{
	grip::ParamSetDescriptor& params = context.params();
	const grip::Value start = fromStored(spec, spec.defaultValue, Stage{});
	switch (spec.kind) {
	case ParamKind::Number:
	case ParamKind::Percent: {
		grip::NumericBuilder<double> builder = spec.kind == ParamKind::Percent ? params.addPercent(spec.key) : params.addDouble(spec.key);
		setRange(builder, spec);
		finish(builder.defaultValue(start.toDouble()), spec, table);
		break;
	}
	case ParamKind::Integer: {
		grip::NumericBuilder<int> builder = params.addInteger(spec.key);
		if (spec.range) {
			builder.range(static_cast<int>(spec.range->first), static_cast<int>(spec.range->second));
		}
		if (const auto& slider = spec.slider ? spec.slider : spec.range) {
			builder.displayRange(static_cast<int>(slider->first), static_cast<int>(slider->second));
		}
		finish(builder.defaultValue(start.toInt()), spec, table);
		break;
	}
	case ParamKind::Angle:
		finish(params.addDouble(spec.key).doubleType(grip::DoubleType::Angle).defaultValue(start.toDouble()), spec, table);
		break;
	case ParamKind::Toggle:
		finish(params.addBoolean(spec.key).defaultValue(start.toBool()), spec, table);
		break;
	case ParamKind::Choice: {
		grip::ChoiceBuilder builder = params.addChoice(spec.key);
		for (const ChoiceEntry& entry : spec.entries) {
			builder.option(entry.name);
		}
		finish(builder.defaultIndex(start.toInt()), spec, table);
		break;
	}
	case ParamKind::Color:
		finish(params.addRGB(spec.key).defaultValue(start.as<grip::RGB>()), spec, table);
		break;
	case ParamKind::ColorAlpha:
		finish(params.addRGBA(spec.key).defaultValue(start.as<grip::RGBA>()), spec, table);
		break;
	case ParamKind::Point:
		finish(params.addDouble2D(spec.key).doubleType(grip::DoubleType::XYAbsolute).defaultCoordinates(grip::CoordinateSystem::Normalised).defaultValue(start.as<grip::Point2D>()), spec, table);
		break;
	case ParamKind::Point3:
		finish(params.addDouble3D(spec.key).defaultValue(start.as<grip::Point3D>()), spec, table);
		break;
	case ParamKind::Text:
	case ParamKind::Font:
		finish(params.addString(spec.key).defaultValue(start.toText()), spec, table);
		break;
	case ParamKind::PathValue:
		finish(params.addPath(spec.key).defaultValue(grip::detail::paramValueAs<grip::PathData>(start, {})), spec, table);
		break;
	case ParamKind::CurvesValue:
	case ParamKind::GradientValue:
	case ParamKind::LevelsValue:
	case ParamKind::Custom:
		finish(params.addCustom(spec.key).defaultValue(start.toText()), spec, table, true);
		if (opensWindow(spec)) {
			ParamSpec button = spec;
			button.id = spec.id + kExtraIdOffset;
			button.kind = ParamKind::Button;
			finish(params.addPushButton(shownName(spec)), button, table);
		}
		break;
	case ParamKind::Button:
	case ParamKind::ViewRow:
		finish(params.addPushButton(spec.key), spec, table);
		break;
	case ParamKind::Group:
		finish(params.addGroup(spec.key).open(!spec.collapsed), spec, table);
		break;
	case ParamKind::Image:
		// An image is a clip.
		break;
	}
}

grip::Error toHost(const Error& error)
{
	const auto code = [&] {
		switch (error.code()) {
		case ErrorCode::Cancelled: return grip::ErrorCode::Cancelled;
		case ErrorCode::Unsupported: return grip::ErrorCode::Unsupported;
		case ErrorCode::InvalidValue: return grip::ErrorCode::Value;
		case ErrorCode::UnreadableData: return grip::ErrorCode::Codec;
		case ErrorCode::NotFound: return grip::ErrorCode::NotFound;
		case ErrorCode::WrongHook: return grip::ErrorCode::WrongPhase;
		case ErrorCode::Memory: return grip::ErrorCode::Memory;
		default: return grip::ErrorCode::Render;
		}
	};
	return error.ok() ? grip::Error::none() : grip::Error::make(code(), error.message(), error.detail());
}

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
