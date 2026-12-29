// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Circle UI: fills an ellipse with green, and the user drags the ellipse's handles over the image.
#include <opengrip/opengrip.hpp>

using namespace opengrip;

namespace {

class CircleUI final : public Effect {
	/*! The outline with a handle at its right end and one at its top. */
	class Outline final : public OverlayPart {
	public:
		Outline(OverlayValues& values, const CircleUI& owner) : OverlayPart(1), values_(values), owner_(owner) {}
		bool hitTest(const Point2D& at, const OverlayGeometry& geometry) override
		{
			const Point2D center = values_.value(owner_.center_);
			const double reach = 8 * geometry.unitsPerPixel();
			sideways_ = std::hypot(at.x - center.x - values_.value(owner_.radiusX_), at.y - center.y) <= reach;
			return sideways_ || std::hypot(at.x - center.x, at.y - center.y - values_.value(owner_.radiusY_)) <= reach;
		}
		bool drag(const Point2D& at, const Point2D&, OverlayModifiers, const OverlayGeometry&) override
		{
			const Point2D center = values_.value(owner_.center_);
			return sideways_ ? values_.set(owner_.radiusX_, std::abs(at.x - center.x)).ok() : values_.set(owner_.radiusY_, std::abs(at.y - center.y)).ok();
		}
		void draw(DrawKit& kit, bool selected, const OverlayGeometry& geometry) override
		{
			const Point2D center = values_.value(owner_.center_);
			const double x = values_.value(owner_.radiusX_);
			const double y = values_.value(owner_.radiusY_);
			kit.setColor(kit.standardColor(OverlayColorRole::Deselected));
			kit.setLineWidth(1);
			kit.ellipse({center.x - x, center.y - y}, {center.x + x, center.y + y});
			drawHandle(kit, {center.x + x, center.y}, 4, selected && sideways_, geometry);
			drawHandle(kit, {center.x, center.y + y}, 4, selected && !sideways_, geometry);
		}

	private:
		OverlayValues& values_;
		const CircleUI& owner_;
		bool sideways_{true};
	};

	void setup(EffectDescriptor& effect) override
	{
		effect.key = "circleui";
		effect.name = "Circle UI (OpenGrip)";
		effect.category = "OpenGrip Trial";
		effect.overlay = true;
	}
	void declare(Parameters& params) override
	{
		radiusX_ = params.number(1, "radiusX", "X Radius").range(0, 4000).slider(0, 250).defaultValue(50);
		radiusY_ = params.number(2, "radiusY", "Y Radius").range(0, 4000).slider(0, 250).defaultValue(50);
		center_ = params.point(3, "center", "Center").defaultValue(Point2D{0.5, 0.5});
	}
	void overlay(Overlay& overlay) const override { overlay.add(std::make_unique<Outline>(overlay.values(), *this)); }
	Error render(const Frame& frame) const override
	{
		const Point2D center = frame.value(center_);
		const double radiusX = frame.value(radiusX_);
		const double radiusY = frame.value(radiusY_);
		if (radiusX == 0 || radiusY == 0) {
			return frame.copy(kInput);
		}
		return frame.forEachPixel([&](const Place& at) {
			const double dx = (at.x - center.x) / radiusX;
			const double dy = (at.y - center.y) / radiusY;
			const Pixel in = frame.at(kInput, at);
			return dx * dx + dy * dy < 1 ? Pixel{0, in.a, 0, in.a} : in;
		});
	}

	NumberParam radiusX_;
	NumberParam radiusY_;
	PointParam center_;
};

}  // namespace

OPENGRIP_EFFECT(CircleUI)
