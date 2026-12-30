// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Every operation of a frame, for both kinds of alpha. The test compares the devices with it.
// An effect renders on the devices that all its kernels have a build for. Blur and Spot have none for OpenCL, so a third
// effect uses only GripTrail, which has one for every device.
#include <opengrip/opengrip.hpp>

OPENGRIP_DECLARE_KERNEL(GripBlur);
OPENGRIP_DECLARE_KERNEL(GripTrail);
OPENGRIP_DECLARE_KERNEL(Spot);

using namespace opengrip;

namespace {

constexpr Input kSecond{3};

class Operations final : public Effect {
public:
	explicit Operations(Alpha alpha, bool everywhere = false) : alpha_(alpha), everywhere_(everywhere) {}
	void setup(EffectDescriptor& effect) override
	{
		effect.key = everywhere_ ? "everywhere" : (alpha_ == Alpha::Straight ? "straight" : "operations");
		effect.name = effect.key;
		effect.alpha = alpha_;
		if (everywhere_) {
			effect.uses(trail_);
		} else {
			effect.uses(blur_).uses(spot_);
		}
	}
	void declare(Parameters& params) override
	{
		if (everywhere_) {
			mode_ = params.choice(1, "mode", "Mode", {{"copy", "Copy"}, {"over", "Over"}, {"place", "Place"}, {"dissolve", "Dissolve"}, {"pixels", "Pixels"}, {"trail", "Trail"}});
		} else {
			mode_ = params.choice(1, "mode", "Mode", {{"copy", "Copy"}, {"over", "Over"}, {"place", "Place"}, {"dissolve", "Dissolve"}, {"pixels", "Pixels"}, {"spot", "Spot"}, {"blur", "Blur"}, {"same", "Same"}});
		}
		second_ = params.image(2, "second", "Second").fallsBackToInput();
		center_ = params.point(3, "center", "Center");
	}
	Error prepare(Prepare& prepare) const override
	{
		prepare.request(kSecond, {.from = second_});
		const std::string mode = prepare.value(mode_);
		if (mode == "same") {
			prepare.passThrough(kSecond);
		} else if (mode == "place") {
			prepare.request(kInput, {.area = prepare.areaOf(kInput)});
		} else if (mode == "blur") {
			prepare.request(kInput, {.area = prepare.requested().grown(6)});
		}
		return Error::none();
	}
	Error render(const Frame& frame) const override
	{
		const std::string mode = frame.value(mode_);
		const Point center = frame.value(center_);
		if (mode == "over") {
			return frame.over(kInput, Picture::make(8, 6, [](int column, int) { return Pixel{0.5f, 0, 0, column < 4 ? 1.0f : 0.5f}; }), center);
		}
		if (mode == "place") {
			return frame.place(kInput, {{{4, 4}, {50, 8}, {60, 40}, {8, 36}}}, 0.75);
		}
		if (mode == "dissolve") {
			return frame.dissolve(kInput, kSecond, 0.25);
		}
		if (mode == "pixels") {
			return frame.forEachPixel(kSecond, [](const Pixel& in, const Place&) { return Pixel{in.g, in.b, in.r, in.a}; });
		}
		if (mode == "spot") {
			return frame.run(spot_, {{"center", center}, {"radius", 6.0}, {"softness", 4.0}, {"outsideGain", 0.25}, {"tint", RGB{1, 0.5, 1}}, {"INVERT", false}});
		}
		if (mode == "blur") {
			return frame.run(blur_, {.values = {{"radius", 5.0}, {"TAPS", 5}, {"INVERT", true}, {"tint", RGB{1, 0.5, 0.25}}}, .images = {{"matte", kSecond}}});
		}
		if (mode == "trail") {
			const Picture ramp = Picture::make(8, 1, [](int column, int) { return Pixel{static_cast<float>(column) / 8, 0.25f, 0.5f, 1}; });
			const Picture stamp = Picture::make(6, 4, [](int column, int) { return column < 3 ? Pixel{0.5f, 0.25f, 0, 0.5f} : Pixel{}; });
			return frame.run(trail_, {.values = {{"mix", 0.25}, {"center", center}, {"radius", 6.0}, {"boost", 0.5}, {"INVERT", false}}, .images = {{"previous", kSecond}}, .pictures = {{"ramp", ramp}, {"stamp", stamp}}});
		}
		return frame.copy(kInput);
	}

private:
	Alpha alpha_;
	bool everywhere_;
	Kernel blur_{OPENGRIP_KERNEL(GripBlur)};
	Kernel spot_{OPENGRIP_KERNEL(Spot)};
	Kernel trail_{OPENGRIP_KERNEL(GripTrail)};
	ChoiceParam mode_;
	ImageParam second_;
	PointParam center_;
};

const detail::Registration kPremultiplied{[] { return std::make_unique<Operations>(Alpha::Premultiplied); }};
const detail::Registration kStraight{[] { return std::make_unique<Operations>(Alpha::Straight); }};
const detail::Registration kEverywhere{[] { return std::make_unique<Operations>(Alpha::Premultiplied, true); }};

}  // namespace
