// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// A generator whose colors go past 1.
#include <opengrip/opengrip.hpp>

using namespace opengrip;

namespace {

class Ramp final : public Effect {
public:
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "ramp";
		effect.name = "Ramp";
		effect.kind = EffectKind::Generator;
	}
	Error render(const Frame& frame) const override
	{
		return frame.forEachPixel([](const Place& place) {
			const float value = 0.125f * static_cast<float>(place.column);
			return Pixel{value, value, value, 1};
		});
	}
};

}  // namespace

OPENGRIP_EFFECT(Ramp)
