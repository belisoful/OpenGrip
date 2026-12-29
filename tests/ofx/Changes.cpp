// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Values that change outside a render: an older schema, saved data, an object of each applied effect, and a thread.
// With OPENGRIP_TEST_OLDER the file is the release before.
#include <opengrip/opengrip.hpp>

#include <atomic>
#include <chrono>
#include <thread>

using namespace opengrip;

namespace {

struct Tally {
	int clicks{0};
	static constexpr std::uint16_t kVersion = 1;
	void encode(ByteWriter& out) const { out.i32(clicks); }
	static bool decode(ByteReader& in, std::uint16_t, Tally& out) { return in.i32(out.clicks); }
	bool operator==(const Tally&) const = default;
};

class Changes final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "changes";
		effect.name = "Changes";
		effect.uses(tally_).uses(own_);
#ifdef OPENGRIP_TEST_OLDER
		effect.ids.openfx = "org.opengrip.fixtures.changes";
#else
		effect.schema = 2;
#endif
	}
	void declare(Parameters& params) override
	{
		gain_ = params.number(1, "gain", "Gain").defaultValue(1);
		click_ = params.button(2, "click", "Click");
		later_ = params.button(3, "later", "Later");
		posted_ = params.number(4, "posted", "Posted");
		tint_ = params.curves(5, "curves", "Curves", {{.key = "tone", .label = "Tone"}});
		custom_ = params.custom<Tally>(6, "custom", "Custom");
		hold_ = params.button(8, "hold", "Hold");
#ifndef OPENGRIP_TEST_OLDER
		added_ = params.number(7, "added", "Added").defaultValue(0.75).valueInOldProjects(0.25);
#endif
	}
	Error upgrade(int fromSchema, Upgrade& values) const override
	{
		// The first release stored a percentage.
		if (fromSchema < 2) {
			values.set(gain_, values.value(gain_) / 100);
		}
		return Error::none();
	}
	Error changed(Change& change) const override
	{
		if (change.is(click_)) {
			Tally tally = change.value(tally_);
			++tally.clicks;
			change.message(std::to_string(tally.clicks) + " saved, " + std::to_string(++*own_.of(change.effectId())) + " here");
			static_cast<void>(change.set(custom_, tally));
			return change.set(tally_, tally);
		}
		if (change.is(later_)) {
			std::thread([id = change.effectId(), posted = posted_] {
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
				postChange(id, [posted](Writer& writer) { return writer.set(posted, 0.75); });
			}).detach();
		}
		if (change.is(hold_)) {
			hold(change.effectId());
		} else {
			userChanged_ = true;
		}
		return Error::none();
	}
	/*! One posted change waits for the user's next one, and another is posted meanwhile. */
	void hold(const EffectId& id) const
	{
		userChanged_ = false;
		std::thread([this, id] {
			postChange(id, [this](Writer& writer) {
				for (int i = 0; i < 200 && !userChanged_; ++i) {
					std::this_thread::sleep_for(std::chrono::milliseconds(10));
				}
				return writer.set(posted_, userChanged_ ? 0.5 : -1);
			});
		}).detach();
		std::thread([this, id] {
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
			postChange(id, [this](Writer& writer) { return writer.set(posted_, writer.value(posted_) + 0.125); });
		}).detach();
	}
	void refresh(Panel& panel) const override { panel.show(posted_, panel.value(gain_) > 0); }
	Error render(const Frame& frame) const override
	{
		const float added = added_.id != 0 ? static_cast<float>(frame.value(added_)) : 0;
		const Pixel out{static_cast<float>(frame.value(gain_)), static_cast<float>(frame.value(custom_).clicks), added, 1};
		return frame.forEachPixel([&](const Place&) { return out; });
	}
	StateEntry<Tally> tally_{"tally"};
	PerEffect<int> own_{[] { return std::make_shared<int>(0); }};
	NumberParam gain_, posted_, added_;
	ButtonParam click_, later_, hold_;
	mutable std::atomic<bool> userChanged_{false};
	CurvesParam tint_;
	CustomParam<Tally> custom_;
};

}  // namespace

OPENGRIP_EFFECT(Changes)
