// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Later: a button starts a thread, and the thread changes a parameter after the click has returned. No example does
// this. It shows what `post` gives on each host.
#include <opengrip/opengrip.hpp>

#include <thread>

using namespace opengrip;

namespace {

class Later final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "later";
		effect.name = "Later (OpenGrip)";
		effect.category = "OpenGrip Trial";
	}
	void declare(Parameters& params) override
	{
		level_ = params.number(1, "level", "Level").range(0, 1);
		start_ = params.button(2, "start", "Change Later");
		other_ = params.number(3, "other", "Other").range(0, 1);
	}
	Error changed(Change& change) const override
	{
		if (change.is(start_)) {
			std::thread([id = change.effectId(), level = level_] {
				std::this_thread::sleep_for(std::chrono::milliseconds(30));
				post(id, [level](Writer& writer) { return writer.set(level, 0.75); });
			}).detach();
		}
		return Error::none();
	}
	Error render(const Frame& frame) const override
	{
		const float level = float(frame.value(level_));
		return frame.forEachPixel([&](const Place&) { return Pixel{level, level, level, 1}; });
	}

	NumberParam level_;
	ButtonParam start_;
	NumberParam other_;
};

}  // namespace

OPENGRIP_EFFECT(Later)
