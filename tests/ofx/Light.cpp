// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Halves linear light, in memory and with a kernel.
#include <opengrip/opengrip.hpp>

OPENGRIP_DECLARE_KERNEL(Spot);

using namespace opengrip;

namespace {

class Light final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "light";
		effect.name = "Light";
		effect.uses(linear_).uses(spot_);
	}
	void declare(Parameters& params) override { kernel_ = params.toggle(1, "kernel", "Kernel"); }
	Error render(const Frame& frame) const override
	{
		if (frame.value(kernel_)) {
			return frame.run(spot_, {{"center", Point{-1000, -1000}}, {"radius", 1.0}, {"softness", 1.0}, {"outsideGain", 0.5}, {"tint", RGB{1, 1, 1}}, {"INVERT", false}});
		}
		return frame.forEachPixel(kInput, [](const Pixel& in, const Place&) { return Pixel{in.r * 0.5f, in.g * 0.5f, in.b * 0.5f, in.a}; });
	}
	LinearLight linear_{2, "space"};
	Kernel spot_{OPENGRIP_KERNEL(Spot)};
	ToggleParam kernel_;
};

}  // namespace

OPENGRIP_EFFECT(Light)
