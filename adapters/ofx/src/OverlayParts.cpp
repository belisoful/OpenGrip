// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "OverlayParts.hpp"

#include "Values.hpp"

#include <algorithm>
#include <cmath>

namespace opengrip {
inline namespace v0 {
namespace ofx {

using detail::ParamSpec;
using detail::Stored;

namespace {

/*! The values that the parts read and write. It follows the time and the place of each event. */
class Session final : public grip::OverlayParameters {
public:
	Session(AppliedEffect& effect, grip::OverlayParameters& host) : effect_(effect), host_(host), access_(effect, effect.host().time().currentTime()), context_(access_.context()), values_(context_, access_) {}

	ControlValues& values() { return values_; }
	const Stage& stage() const { return access_.stage(); }
	void moveTo(double hostTime)
	{
		access_.moveTo(hostTime);
		context_.moment = access_.context().moment;
	}
	/*! Closes the undo step of a write outside a drag. The host's overlay holds one step for a whole drag. */
	void endEvent() { access_.endEdit(); }

	bool getPoint(grip::ParameterId id, grip::Time time, grip::Point2D& out) override
	{
		const Stored value = read(id, time);
		const Point* point = std::get_if<Point>(&value);
		if (point != nullptr) {
			out = *point;
		}
		return point != nullptr;
	}
	bool setPoint(grip::ParameterId id, grip::Time, const grip::Point2D& value) override { return write(id, Point(value)); }
	bool getNumber(grip::ParameterId id, grip::Time time, double& out) override
	{
		return std::visit([&](const auto& value) {
			if constexpr (std::is_arithmetic_v<std::decay_t<decltype(value)>>) {
				out = static_cast<double>(value);
				return true;
			} else {
				return false;
			}
		}, read(id, time));
	}
	bool setNumber(grip::ParameterId id, grip::Time, double value) override
	{
		const ParamSpec* spec = effect_.model().params().find(id);
		if (spec == nullptr) {
			return false;
		}
		switch (spec->kind) {
		case ParamKind::Integer:
		case ParamKind::Choice:
			return write(id, static_cast<int>(std::lround(value)));
		case ParamKind::Toggle:
			return write(id, value != 0);
		default:
			return write(id, value);
		}
	}
	bool getPath(grip::ParameterId id, grip::Time time, grip::PathData& out) override
	{
		const Stored value = read(id, time);
		const Bytes* bytes = std::get_if<Bytes>(&value);
		return bytes != nullptr && !grip::PathData::decode(*bytes, out);
	}
	bool setPath(grip::ParameterId id, grip::Time, const grip::PathData& value) override { return write(id, value.encode()); }
	bool hostDrawsHandle(grip::ParameterId id) override { return host_.hostDrawsHandle(id); }

private:
	Stored read(ParameterId id, double hostTime) const
	{
		const ParamSpec* spec = effect_.model().params().find(id);
		return spec != nullptr ? access_.read(*spec, stage().timeOf(hostTime)) : Stored();
	}
	bool write(ParameterId id, const Stored& value)
	{
		const ParamSpec* spec = effect_.model().params().find(id);
		return spec != nullptr && access_.write(*spec, value).ok();
	}

	AppliedEffect& effect_;
	grip::OverlayParameters& host_;
	LiveAccess access_;
	detail::Context context_;
	ControlValues values_;
};

/*! Draws in the image's plane on the host's canvas. */
class ShiftedKit final : public grip::DrawKit {
public:
	ShiftedKit(grip::DrawKit& kit, Point origin) : kit_(kit), origin_(origin) {}
	grip::OverlayColor standardColor(grip::OverlayColorRole role) override { return kit_.standardColor(role); }
	void setColor(const grip::OverlayColor& color) override { kit_.setColor(color); }
	void setLineWidth(float width) override { kit_.setLineWidth(width); }
	void setStipple(grip::OverlayStipple pattern) override { kit_.setStipple(pattern); }
	void lines(const std::vector<grip::Point2D>& points) override { kit_.lines(moved(points)); }
	void lineStrip(const std::vector<grip::Point2D>& points) override { kit_.lineStrip(moved(points)); }
	void lineLoop(const std::vector<grip::Point2D>& points) override { kit_.lineLoop(moved(points)); }
	void rectangle(const grip::Point2D& a, const grip::Point2D& b) override { kit_.rectangle(moved(a), moved(b)); }
	void polygon(const std::vector<grip::Point2D>& points) override { kit_.polygon(moved(points)); }
	void ellipse(const grip::Point2D& a, const grip::Point2D& b) override { kit_.ellipse(moved(a), moved(b)); }
	void text(const std::string& utf8, const grip::Point2D& position, grip::OverlayTextAlign align) override { kit_.text(utf8, moved(position), align); }
	grip::Point2D textSize(const std::string& utf8) override { return kit_.textSize(utf8); }
	void image(const grip::ImageView& image, const grip::Point2D& a, const grip::Point2D& b) override { kit_.image(image, moved(a), moved(b)); }

private:
	grip::Point2D moved(const grip::Point2D& p) const { return {p.x + origin_.x, p.y + origin_.y}; }
	std::vector<grip::Point2D> moved(std::vector<grip::Point2D> points) const
	{
		for (grip::Point2D& point : points) {
			point = moved(point);
		}
		return points;
	}
	grip::DrawKit& kit_;
	Point origin_;
};

/*! One part of the effect as a part of the host's overlay. */
class ShiftedPart final : public grip::OverlayPart {
public:
	ShiftedPart(Session& session, grip::OverlayPart& part) : OverlayPart(part.partId()), session_(session), part_(part) {}

	bool hitTest(const grip::Point2D& at, const grip::OverlayGeometry& geometry) override
	{
		return event(geometry, [&](const grip::OverlayGeometry& own) { return part_.hitTest(session_.stage().in(at), own); });
	}
	bool drag(const grip::Point2D& at, const grip::Point2D& delta, grip::OverlayModifiers modifiers, const grip::OverlayGeometry& geometry) override
	{
		return event(geometry, [&](const grip::OverlayGeometry& own) { return part_.drag(session_.stage().in(at), delta, modifiers, own); });
	}
	bool penDown(const grip::Point2D& at, grip::OverlayModifiers modifiers, const grip::OverlayGeometry& geometry) override
	{
		return event(geometry, [&](const grip::OverlayGeometry& own) { return part_.penDown(session_.stage().in(at), modifiers, own); });
	}
	bool doubleClick(const grip::Point2D& at, grip::OverlayModifiers modifiers, const grip::OverlayGeometry& geometry) override
	{
		return event(geometry, [&](const grip::OverlayGeometry& own) { return part_.doubleClick(session_.stage().in(at), modifiers, own); });
	}
	bool keyDown(int keySymbol, grip::OverlayModifiers modifiers, const grip::OverlayGeometry& geometry) override
	{
		return event(geometry, [&](const grip::OverlayGeometry& own) { return part_.keyDown(keySymbol, modifiers, own); });
	}
	void draw(grip::DrawKit& kit, bool selected, const grip::OverlayGeometry& geometry) override
	{
		event(geometry, [&](const grip::OverlayGeometry& own) {
			ShiftedKit shifted(kit, session_.stage().origin);
			part_.draw(shifted, selected, own);
			return true;
		});
	}
	bool handlesConstrainDrag() const override { return part_.handlesConstrainDrag(); }
	bool handlesFineDrag() const override { return part_.handlesFineDrag(); }
	bool standsDown(grip::OverlayParameters&) const override { return part_.standsDown(session_); }

private:
	template <typename Work>
	bool event(grip::OverlayGeometry geometry, const Work& work)
	{
		session_.moveTo(geometry.time);
		geometry.imageBounds = {0, 0, session_.stage().size.width, session_.stage().size.height};
		bool result = false;
		const Error error = detail::guarded([&] { return result = work(geometry), Error::none(); });
		session_.endEvent();
		if (error) {
			detail::logOnce("An on-screen part failed: " + error.detail());
		}
		return error.ok() && result;
	}
	Session& session_;
	grip::OverlayPart& part_;
};

class HostOverlay final : public grip::OverlayControl {
public:
	HostOverlay(AppliedEffect& effect, grip::OverlayParameters& parameters) : OverlayControl(parameters), session_(effect, parameters), inner_(session_)
	{
		Overlay overlay(session_.values());
		if (const Error error = effect.model().overlay(overlay)) {
			effect.host().log().error("The on-screen controls are missing: " + error.message() + " " + error.detail());
			return;
		}
		// The inner control holds the parts, because a part reads its parameters through its control.
		inner_.addParts(overlay.take());
		for (const auto& part : inner_.parts()) {
			addPart(std::make_unique<ShiftedPart>(session_, *part));
		}
	}

private:
	Session session_;
	grip::OverlayControl inner_;
};

}  // namespace

std::unique_ptr<grip::OverlayControl> makeOverlay(AppliedEffect& effect, grip::OverlayParameters& parameters)
{
	return std::make_unique<HostOverlay>(effect, parameters);
}

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
