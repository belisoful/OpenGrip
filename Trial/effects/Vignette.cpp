// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Vignette: darkens the corners of its source with a Slang kernel.
#include <opengrip/opengrip.hpp>

OPENGRIP_DECLARE_KERNEL(VignetteKernel);

using namespace opengrip;

namespace {

class Vignette final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "vignette";
		effect.name = "Vignette (OpenGrip)";
		effect.category = "OpenGrip Trial";
		effect.kernels = true;
	}
	void declare(Parameters& params) override
	{
		amount_ = params.number(1, "amount", "Amount").range(0, 1).defaultValue(0.5);
		params.group(2, 5, "Shape", [&] {
			radius_ = params.number(3, "radius", "Radius").range(0, 2).slider(0, 1).defaultValue(0.5);
			softness_ = params.number(4, "softness", "Softness").range(0, 2).slider(0, 1).defaultValue(0.5);
		});
	}
	Error render(const Frame& frame) const override
	{
		return frame.run(kernel_, {{"amount", Value(frame.value(amount_))}, {"radius", Value(frame.value(radius_))}, {"softness", Value(frame.value(softness_))}});
	}

	Kernel kernel_{OPENGRIP_KERNEL(VignetteKernel)};
	NumberParam amount_;
	NumberParam radius_;
	NumberParam softness_;
};

}  // namespace

OPENGRIP_EFFECT(Vignette)
