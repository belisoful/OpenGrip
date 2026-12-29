// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// An effect whose values are set in editors and views: curves, a gradient, levels, a custom value, and a row without one.
#include <opengrip/opengrip.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <thread>

using namespace opengrip;

namespace {

/*! A position in a unit square. */
struct Spot {
	double x{0.5}, y{0.5};
	static constexpr std::uint16_t kVersion = 1;
	void encode(ByteWriter& out) const
	{
		out.f64(x);
		out.f64(y);
	}
	static bool decode(ByteReader& in, std::uint16_t, Spot& out) { return in.f64(out.x) && in.f64(out.y); }
	bool operator==(const Spot&) const = default;
};

struct Presses {
	int count{0};
	static constexpr std::uint16_t kVersion = 1;
	void encode(ByteWriter& out) const { out.i32(count); }
	static bool decode(ByteReader& in, std::uint16_t, Presses& out) { return in.i32(out.count); }
	bool operator==(const Presses&) const = default;
};

/*! A field with a point that the user drags. */
class SpotView final : public View {
public:
	SpotView(ControlValues& values, CustomParam<Spot> spot) : values_(values), spot_(spot) {}
	void draw(DrawKit& kit) override
	{
		const Spot spot = values_.value(spot_);
		kit.setColor({0.15F, 0.15F, 0.2F, 1});
		kit.rectangle({0, 0}, {size().width, size().height});
		kit.setColor({1, 0.8F, 0.2F, 1});
		kit.setLineWidth(3);
		const CanvasPoint at{spot.x * size().width, spot.y * size().height};
		kit.ellipse({at.x - 8, at.y - 8}, {at.x + 8, at.y + 8});
	}
	void mouseDown(const ViewMouse& mouse) override { put(mouse.position); }
	void mouseDragged(const ViewMouse& mouse) override { put(mouse.position); }
	std::vector<ViewMenuItem> menu(const CanvasPoint&) override
	{
		return {{.title = "Center", .action = [this] { static_cast<void>(values_.set(spot_, Spot{})); }}, {.title = "Fail", .action = [] { throw std::runtime_error("a view that fails"); }}};
	}

private:
	void put(const CanvasPoint& at) { static_cast<void>(values_.set(spot_, Spot{std::clamp(at.x / size().width, 0.0, 1.0), std::clamp(at.y / size().height, 0.0, 1.0)})); }
	ControlValues& values_;
	CustomParam<Spot> spot_;
};

/*! Shows a text, and counts presses in saved data. */
class CountView final : public View {
public:
	CountView(ControlValues& values, const StateEntry<Presses>& presses, IntegerParam changes) : values_(values), presses_(presses), changes_(changes) {}
	void draw(DrawKit& kit) override
	{
		kit.setColor(kit.standardColor(DrawColorRole::Text));
		kit.text(std::to_string(values_.value(presses_).count) + " presses, " + std::to_string(values_.value(changes_)) + " changes, frame " + std::to_string(values_.time().frameIndex(values_.clip() ? values_.clip()->rate : Rate{24, 1})), {10, size().height / 2}, DrawTextAlign::LeftBottom);
	}
	void mouseDown(const ViewMouse&) override { static_cast<void>(values_.set(presses_, Presses{values_.value(presses_).count + 1})); }

private:
	ControlValues& values_;
	const StateEntry<Presses>& presses_;
	IntegerParam changes_;
};

class Controls final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "controls";
		effect.name = "Controls (OpenGrip)";
		effect.category = "OpenGrip";
		effect.pixelLocal = true;
		effect.uses(presses_);
	}
	void declare(Parameters& params) override
	{
		curves_ = params.curves(1, "curves", "Curves", channels_);
		levels_ = params.levels(2, "levels", "Levels");
		useGradient_ = params.toggle(3, "useGradient", "Use Gradient").defaultValue(true);
		gradient_ = params.gradient(4, "gradient", "Gradient");
		spot_ = params.custom<Spot>(5, "spot", "Spot").control({200, 160});
		count_ = params.view(6, "count", "Count", {260, 60});
		changes_ = params.integer(7, "changes", "Changes");
		plain_ = params.custom<Presses>(8, "plain", "Plain");
		later_ = params.button(9, "later", "Change Later");
	}
	Error changed(Change& change) const override
	{
		if (change.is(later_)) {
			std::thread([id = change.effectId(), changes = changes_] { postChange(id, [changes](Writer& writer) { return writer.set(changes, kLocked); }); }).detach();
		}
		if (change.is(curves_) || change.is(gradient_) || change.is(levels_) || change.is(spot_)) {
			return change.set(changes_, change.value(changes_) + 1);
		}
		return Error::none();
	}
	void refresh(Panel& panel) const override
	{
		panel.enable(curves_, panel.value(changes_) != kLocked);
		panel.enable(gradient_, panel.value(useGradient_));
		panel.rename(spot_, panel.value(spot_) == Spot{} ? "Spot" : "Spot (moved)");
	}
	std::unique_ptr<View> control(ParameterId id, ControlValues& values) const override
	{
		if (id == spot_.id) {
			return std::make_unique<SpotView>(values, spot_);
		}
		return id == count_.id ? std::make_unique<CountView>(values, presses_, changes_) : nullptr;
	}
	Error render(const Frame& frame) const override
	{
		const Curves curves = frame.value(curves_);
		const Levels levels = frame.value(levels_);
		const Gradient gradient = frame.value(gradient_);
		const bool useGradient = frame.value(useGradient_);
		const double shade = 0.5 + frame.value(spot_).y;
		const auto* tone = curves.curve("tone");
		return frame.forEachPixel(kInput, [&](const Pixel& in, const Place&) {
			const auto one = [&](float v) { return tone != nullptr ? tone->evaluate(std::clamp(static_cast<double>(v), 0.0, 1.0)) : static_cast<double>(v); };
			RGBA color = levels.apply({one(in.r), one(in.g), one(in.b), in.a});
			if (useGradient) {
				color = gradient.colorAt((color.r + color.g + color.b) / 3);
			}
			return Pixel{static_cast<float>(color.r * shade), static_cast<float>(color.g * shade), static_cast<float>(color.b * shade), in.a};
		});
	}

	/*! The number of changes that `later` writes. The curves end there. */
	static constexpr int kLocked = 100;
	const std::vector<CurveChannel> channels_{{.key = "tone", .label = "Tone"}, {.key = "other", .label = "Other"}};
	StateEntry<Presses> presses_{"presses"};
	CurvesParam curves_;
	LevelsParam levels_;
	GradientParam gradient_;
	CustomParam<Spot> spot_;
	CustomParam<Presses> plain_;
	ViewParam count_;
	ButtonParam later_;
	ToggleParam useGradient_;
	IntegerParam changes_;
};

}  // namespace

OPENGRIP_EFFECT(Controls)
