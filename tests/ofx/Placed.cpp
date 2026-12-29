// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Shows the positions and the times that a hook sees, beside the next frame of the input.
#include <opengrip/opengrip.hpp>

using namespace opengrip;

namespace {

constexpr Input kAhead{3};

class Placed final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "placed";
		effect.name = "Placed";
		effect.variesOverTime = true;
		effect.readsOtherTimes = true;
		effect.changesSize = true;
		effect.drawsOverlay = true;
	}
	void declare(Parameters& params) override
	{
		center_ = params.point(1, "center", "Center");
		fade_ = params.button(2, "fade", "Fade");
		level_ = params.number(3, "level", "Level");
		corner_ = params.button(4, "corner", "To the Corner");
		moves_ = params.integer(5, "moves", "Moves");
	}
	Error changed(Change& change) const override
	{
		if (change.is(corner_)) {
			return change.set(center_, Point{0, 0});
		}
		if (change.is(center_)) {
			return change.set(moves_, change.value(moves_) + 1);
		}
		return change.is(fade_) && change.clip() ? change.setKeys(level_, {{change.clip()->at(0), 0}, {change.clip()->at(1), 9}}) : Error::none();
	}
	void overlay(Overlay& overlay) const override { overlay.add(std::make_unique<tools::PointHandlePart>(1, center_.id)); }
	Error prepare(Prepare& prepare) const override
	{
		const Size size = prepare.size();
		prepare.output(Rect{0, 0, size.width, size.height}.grown(4));
		prepare.request(kAhead, {.area = Rect{0, 0, size.width, 8}, .time = Time::ofFrame(prepare.frameIndex() + 1, prepare.clip() ? prepare.clip()->rate : Rate{})});
		return Error::none();
	}
	Error render(const Frame& frame) const override
	{
		const Image ahead = frame.image(kAhead);
		const Point center = frame.value(center_);
		const float level = static_cast<float>(frame.value(level_));
		const double frames = frame.clip() ? frame.clip()->duration.frames(frame.clip()->rate) : 0;
		return frame.forEachPixel([&](const Place& at) {
			if (at.y < 8) {
				return ahead.at(at);
			}
			if (at.y < 16) {
				return Pixel{static_cast<float>(frame.frameIndex()), level, static_cast<float>(frames), 1};
			}
			return Pixel{static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(center.x + 100 * center.y), 1};
		});
	}
	PointParam center_;
	ButtonParam fade_;
	NumberParam level_;
	ButtonParam corner_;
	IntegerParam moves_;
};

}  // namespace

OPENGRIP_EFFECT(Placed)
