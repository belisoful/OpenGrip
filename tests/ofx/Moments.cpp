// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Writes over the image what the host says about the moment, for a look at a real host.
#include <opengrip/opengrip.hpp>

#include <atomic>
#include <cstdio>

using namespace opengrip;

namespace {

/*! How often the host asked and rendered, over all applied effects. */
std::atomic<int> asked{0};
std::atomic<int> drawn{0};

class Moments final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "moments";
		effect.name = "Moments (OpenGrip)";
		effect.category = "OpenGrip";
		effect.variesOverTime = true;
	}
	void declare(Parameters& params) override
	{
		center_ = params.point(1, "center", "Center");
		menu_ = params.choice(2, "menu", "Menu", {{"one", "One"}, {"two", "Two"}});
		level_ = params.number(3, "level", "Level");
		later_ = params.button(4, "later", "Change Later");
	}
	Error changed(Change& change) const override
	{
		if (change.is(later_)) {
			const Posted posted = postChange(change.effectId(), [this](Writer& writer) { return writer.set(level_, writer.value(level_) + 1); });
			change.message(posted == Posted::Ran ? "ran" : posted == Posted::Waiting ? "waiting" : "gone");
		}
		return Error::none();
	}
	Error prepare(Prepare& prepare) const override
	{
		const Size size = prepare.size();
		const Point center = prepare.value(center_);
		const Rect part = prepare.requested();
		const std::optional<Rect> input = prepare.areaOf(kInput);
		char text[400];
		std::snprintf(text, sizeof text, "frame %lld of %.2f at %.3f, %.0f x %.0f, input %.0f %.0f %.0f %.0f, scale %.3f %.3f, part %.0f %.0f %.0f %.0f, center %.0f %.0f, %s, level %.0f, asked %d, drawn %d", static_cast<long long>(prepare.frameIndex()),
		              prepare.clip() ? prepare.clip()->duration.frames(prepare.clip()->rate) : -1.0, prepare.clip() ? prepare.clip()->rate.value() : 0.0, size.width, size.height, input ? input->x1 : -1, input ? input->y1 : -1,
		              input ? input->x2 : -1, input ? input->y2 : -1, prepare.scale().x, prepare.scale().y, part.x1, part.y1, part.x2, part.y2, center.x, center.y, prepare.value(menu_).c_str(), prepare.value(level_), ++asked, drawn.load());
		prepare.keepLater<Picture>([line = std::string(text), pixels = size.width * prepare.scale().x / 80] { return textPicture(line, {.size = pixels}); });
		return Error::none();
	}
	Error render(const Frame& frame) const override
	{
		++drawn;
		return frame.over(kInput, frame.kept<Picture>(), {frame.size().width / 2, frame.size().height / 2});
	}

	PointParam center_;
	ChoiceParam menu_;
	NumberParam level_;
	ButtonParam later_;
};

}  // namespace

OPENGRIP_EFFECT(Moments)
