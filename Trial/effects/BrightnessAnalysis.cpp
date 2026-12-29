// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Brightness Analysis: a button measures every frame, and the render gives each frame the same brightness.
#include <opengrip/opengrip.hpp>

#include <cstring>

OPENGRIP_DECLARE_KERNEL(EqualizeKernel);

using namespace opengrip;

namespace {

constexpr RGB kWeights{0.2126, 0.7152, 0.0722};

/*! Keeps the mean luminance of each frame. */
class BrightnessPass final : public AnalysisPass {
	Error frame(const AnalysisFrame& frame, Bytes& record) override
	{
		const Pixel mean = frame.average();
		const double luminance = mean.r * kWeights.r + mean.g * kWeights.g + mean.b * kWeights.b;
		record.resize(sizeof luminance);
		std::memcpy(record.data(), &luminance, sizeof luminance);
		return Error::none();
	}
};

class BrightnessAnalysis final : public Effect {
	struct Gain {
		double value{1};
	};

	void setup(EffectDescriptor& effect) override
	{
		effect.key = "brightness";
		effect.name = "Brightness (OpenGrip)";
		effect.category = "OpenGrip Trial";
		effect.variesOverTime = true;
		effect.kernels = true;
		effect.analysis = std::make_shared<Analysis>(Analysis{"brightness", [] { return std::make_unique<BrightnessPass>(); }});
	}
	void declare(Parameters& params) override
	{
		brightness_ = params.number(1, "brightness", "Desired Brightness").range(0, 10).slider(0, 1).defaultValue(0.5);
		start_ = params.button(2, "start", "Start Analysis");
		backward_ = params.toggle(3, "backward", "Backwards Analysis");
	}
	Error changed(Change& change) const override { return change.is(start_) ? change.startAnalysis(change.value(backward_)) : Error::none(); }
	Error prepare(Prepare& prepare) const override
	{
		Gain gain;
		if (const auto records = prepare.records()) {
			const std::optional<Bytes> record = records->at(prepare.frame());
			double luminance = 0;
			if (record && record->size() == sizeof luminance) {
				std::memcpy(&luminance, record->data(), sizeof luminance);
			}
			gain.value = luminance == 0 ? 1 : prepare.value(brightness_) / luminance;
		}
		prepare.keep(gain);
		return Error::none();
	}
	Error render(const Frame& frame) const override { return frame.run(kernel_, {{"gain", Value(frame.kept<Gain>().value)}, {"weights", Value(kWeights)}}); }

	Kernel kernel_{OPENGRIP_KERNEL(EqualizeKernel)};
	NumberParam brightness_;
	ButtonParam start_;
	ToggleParam backward_;
};

}  // namespace

OPENGRIP_EFFECT(BrightnessAnalysis)
