// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Title: draws a line of text over the image. Two buttons write a fade as keyframes and remove it.
#include <opengrip/opengrip.hpp>

using namespace opengrip;

namespace {

class Title final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "title";
		effect.name = "Title (OpenGrip)";
		effect.category = "OpenGrip Trial";
	}
	void declare(Parameters& params) override
	{
		text_ = params.text(1, "text", "Text").defaultValue("Title");
		center_ = params.point(2, "center", "Center").defaultValue(Point2D{0.5, 0.5});
		size_ = params.number(3, "size", "Size").range(1, 2000).defaultValue(120);
		color_ = params.color(4, "color", "Color").defaultValue(RGB{1, 1, 1});
		opacity_ = params.percent(5, "opacity", "Opacity").defaultValue(1);
		fade_ = params.button(6, "fade", "Fade In and Out");
		noFade_ = params.button(7, "noFade", "Remove Fade");
	}
	Error changed(Change& change) const override
	{
		if (change.is(fade_)) {
			return change.setKeys(opacity_, {{0, 0}, {0.1, 1}, {0.9, 1}, {1, 0}});
		}
		if (change.is(noFade_)) {
			const Error error = change.setKeys(opacity_, {});
			return error.ok() ? change.set(opacity_, 1.0) : error;
		}
		return Error::none();
	}
	Error prepare(Prepare& prepare) const override
	{
		const RGB color = prepare.value(color_);
		TextStyle style;
		style.size = prepare.value(size_) * prepare.scale().y;
		style.color = {color.r, color.g, color.b, prepare.value(opacity_)};
		auto image = base::textImage(prepare.value(text_), style, 0);
		prepare.keep(Picture(image ? std::make_shared<const base::ImageBuffer>(std::move(*image)) : nullptr));
		return Error::none();
	}
	Error render(const Frame& frame) const override { return frame.over(kInput, frame.kept<Picture>(), frame.value(center_)); }

	TextParam text_;
	PointParam center_;
	NumberParam size_;
	ColorParam color_;
	PercentParam opacity_;
	ButtonParam fade_;
	ButtonParam noFade_;
};

}  // namespace

OPENGRIP_EFFECT(Title)
