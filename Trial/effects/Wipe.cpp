// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Wipe: a transition whose edge crosses the image at an angle. The kind of the effect adds the second image and
// the progress, so nothing here names a host's way to state them.
#include <opengrip/opengrip.hpp>

#include <numbers>

using namespace opengrip;

namespace {

class Wipe final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "wipe";
		effect.name = "Wipe (OpenGrip)";
		effect.category = "OpenGrip Trial";
		effect.kind = EffectKind::Transition;
	}
	void declare(Parameters& params) override
	{
		angle_ = params.angle(1, "angle", "Angle");
		softness_ = params.number(2, "softness", "Softness").range(0, 1).defaultValue(0.1);
	}
	Error render(const Frame& frame) const override
	{
		const double radians = frame.value(angle_) * std::numbers::pi / 180;
		const double dx = std::cos(radians);
		const double dy = std::sin(radians);
		const double softness = std::max(frame.value(softness_), 1e-6);
		const Point2D size = frame.size();
		// The edge runs over the image along the angle, from 0 to 1.
		const double low = std::min(dx, 0.0) + std::min(dy, 0.0);
		const double span = std::abs(dx) + std::abs(dy);
		const double edge = frame.progress() * (1 + softness);
		return frame.forEachPixel([&](const Place& at) {
			const double along = (at.x / size.x * dx + at.y / size.y * dy - low) / span;
			const float t = float(std::clamp((edge - along) / softness, 0.0, 1.0));
			const Pixel a = frame.at(kInput, at);
			const Pixel b = frame.at(kNext, at);
			return Pixel{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
		});
	}

	AngleParam angle_;
	NumberParam softness_;
};

}  // namespace

OPENGRIP_EFFECT(Wipe)
