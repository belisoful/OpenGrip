// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// A generator. Its lowest rows go past 1, and the others rise so little that 8 bits show only a few steps.
// Its button always fails.
#include <opengrip/opengrip.hpp>

using namespace opengrip;

namespace {

class Ramp final : public Effect {
public:
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "ramp";
		effect.name = "Ramp (OpenGrip)";
		effect.category = "OpenGrip";
		effect.kind = EffectKind::Generator;
	}
	void declare(Parameters& params) override { refuse_ = params.button(1, "refuse", "Refuse"); }
	Error changed(Change& change) const override
	{
		return change.is(refuse_) ? Error::make(ErrorCode::Unsupported, "The ramp has nothing to refuse.") : Error::none();
	}
	Error render(const Frame& frame) const override
	{
		return frame.forEachPixel([](const Place& place) {
			const auto column = static_cast<float>(place.column);
			const float value = place.row < 24 ? 0.125f * column : 0.4f + 0.00001f * column;
			return Pixel{value, value, value, 1};
		});
	}

private:
	ButtonParam refuse_;
};

}  // namespace

OPENGRIP_EFFECT(Ramp)
