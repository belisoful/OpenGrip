// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "Check.hpp"

#include <opengrip/nullhost/NullHost.hpp>

#include <atomic>
#include <cmath>
#include <stdexcept>

using namespace opengrip;
using nullhost::Answer;
using nullhost::NullHost;

namespace {

struct Count {
	int clicks{0};
	static constexpr std::uint16_t kVersion = 1;
	void encode(ByteWriter& out) const { out.i32(clicks); }
	static bool decode(ByteReader& in, std::uint16_t, Count& out) { return in.i32(out.clicks); }
	bool operator==(const Count&) const = default;
};

class Mean final : public AnalysisPass {
public:
	explicit Mean(IntegerParam frames) : frames_(frames) {}
	Error frame(const AnalysisFrame& frame, Bytes& record) override
	{
		ByteWriter(record).f64(static_cast<double>(frame.image.average().r));
		++count_;
		return Error::none();
	}
	Error ended(Writer& writer) override { return writer.set(frames_, count_); }

private:
	IntegerParam frames_;
	int count_{0};
};

/*! Uses most of the contract, and keeps its rules. */
class Good : public Effect {
public:
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "good";
		effect.name = "Good";
		effect.schema = 2;
		effect.uses(count_).uses(objects_).uses(mean_);
	}
	void declare(Parameters& params) override
	{
		gain_ = params.number(1, "gain", "Gain").range(0, 4).defaultValue(1);
		center_ = params.point(2, "center", "Center").defaultValue(Point{0.25, 0.5});
		mode_ = params.choice(3, "mode", "Mode", {{"soft", "Soft"}, {"hard", "Hard"}}).defaultValue("hard");
		count = params.button(4, "count", "Count");
		frames_ = params.integer(5, "frames", "Frames");
		measure = params.button(6, "measure", "Measure");
		keys = params.button(7, "keys", "Keys");
	}
	Error upgrade(int fromSchema, Upgrade& values) const override
	{
		// The first schema stored a percentage.
		if (fromSchema < 2) {
			values.set(gain_, values.value(gain_) / 100);
		}
		return Error::none();
	}
	Error changed(Change& change) const override
	{
		if (change.is(count)) {
			Count saved = change.value(count_);
			++saved.clicks;
			++*objects_.of(change.effectId());
			change.message(std::to_string(saved.clicks));
			return change.set(count_, saved);
		}
		if (change.is(measure)) {
			return change.startAnalysis(mean_, {.first = Time{0, 1}, .last = Time{1, 2}});
		}
		if (change.is(keys)) {
			return change.setKeys(gain_, {{Time{0, 1}, 0.0}, {Time{1, 1}, 9.0}});
		}
		return Error::none();
	}
	void refresh(Panel& panel) const override
	{
		const bool hard = panel.value(mode_) == "hard";
		panel.show(center_, hard);
		panel.rename(gain_, hard ? "Hard Gain" : "Gain");
		panel.entries(mode_, {{"hard", "Harder"}});
	}
	Error prepare(Prepare& prepare) const override
	{
		prepare.request(kInput, {.area = prepare.requested().grown(1)});
		const double gain = prepare.value(gain_);
		if (gain == 1) {
			prepare.passThrough(kInput);
		}
		prepare.keepLater<double>([this, gain] { return ++made, gain; });
		return Error::none();
	}
	Error render(const Frame& frame) const override
	{
		const double gain = frame.kept<double>();
		const Image image = frame.image(kInput);
		const double step = 1 / frame.scale().x;
		return frame.forEachPixel([&](const Place& at) {
			const Pixel left = image.at({at.x - step, at.y, at.column - 1, at.row});
			return mix(Pixel{0, 0, 0, left.a}, left, gain);
		});
	}
	NumberParam gain_;
	PointParam center_;
	ChoiceParam mode_;
	ButtonParam count, measure, keys;
	IntegerParam frames_;
	StateEntry<Count> count_{"count"};
	PerEffect<int> objects_{[] { return std::make_shared<int>(0); }};
	Analysis mean_{"mean", [this](const Values&) { return std::make_unique<Mean>(frames_); }};
	mutable std::atomic<int> made{0};
};

/*! An effect of a few functions, for one mistake each. */
class Small : public Effect {
public:
	std::function<void(EffectDescriptor&)> set;
	std::function<void(Parameters&)> declares;
	std::function<Error(Prepare&)> prepares;
	std::function<Error(const Frame&)> renders{[](const Frame& frame) { return frame.copy(kInput); }};
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "small";
		effect.name = "Small";
		if (set) {
			set(effect);
		}
	}
	void declare(Parameters& params) override
	{
		if (declares) {
			declares(params);
		}
	}
	Error prepare(Prepare& prepare) const override { return prepares ? prepares(prepare) : Error::none(); }
	Error render(const Frame& frame) const override { return renders(frame); }
};

bool finds(NullHost& host, std::string_view text)
{
	for (const std::string& problem : host.problems()) {
		if (problem.find(text) != std::string::npos) {
			return true;
		}
	}
	for (const std::string& problem : host.problems()) {
		std::cerr << "    found: " << problem << '\n';
	}
	return false;
}

bool clean(NullHost& host)
{
	for (const std::string& problem : host.problems()) {
		std::cerr << "    " << problem << '\n';
	}
	return host.problems().empty();
}

bool checked(const std::function<void(Small&)>& make, std::string_view text)
{
	auto effect = std::make_unique<Small>();
	make(*effect);
	NullHost host(std::move(effect));
	host.check();
	return text.empty() ? clean(host) : finds(host, text);
}

void goodEffect()
{
	auto owned = std::make_unique<Good>();
	const Good& effect = *owned;
	NullHost host(std::move(owned));
	CHECK(host.look(effect.center_.id).shown);
	CHECK(host.look(effect.gain_.id).name == "Hard Gain");
	CHECK((host.look(effect.mode_.id).entries == std::vector<std::string>{"Soft", "Harder"}));
	CHECK(host.value(effect.center_) == Point{16, 18});

	// A pass over the input runs no render.
	const Answer same = host.render({});
	CHECK(same.error.ok());
	CHECK(same.plan.passThrough == kInput);
	CHECK(effect.made == 0);
	CHECK((same.image.at({0, 0, 3, 4}) == nullhost::ramp({3.5, 4.5}, 0)));

	CHECK(host.set(effect.gain_, 9).ok());
	CHECK(host.value(effect.gain_) == 4);
	CHECK(host.set(effect.gain_, 0.5).ok());
	const Answer half = host.render({});
	CHECK(effect.made == 1);
	CHECK(std::abs(half.image.at({0, 0, 3, 4}).r - 0.5F * nullhost::ramp({2.5, 4.5}, 0).r) < 1e-6F);
	CHECK(!host.set(effect.mode_, "none").ok());
	CHECK(host.set(effect.mode_, "soft").ok());
	CHECK(!host.look(effect.center_.id).shown);

	// Saved data, an object, and a message.
	CHECK(host.click(effect.count).ok());
	CHECK(host.click(effect.count).ok());
	CHECK((host.messages() == std::vector<std::string>{"1", "2"}));

	// Frames 0 to 12.
	CHECK(host.click(effect.measure).ok());
	CHECK(host.value(effect.frames_) == 13);

	// Keyframes, and the range for each.
	CHECK(host.click(effect.keys).ok());
	CHECK(host.value(effect.gain_, {1, 2}) == 2);
	CHECK(host.value(effect.gain_, {3, 2}) == 4);
	host.check();
	CHECK(clean(host));
}

void hostWithoutKeyframes()
{
	auto owned = std::make_unique<Good>();
	const Good& effect = *owned;
	NullHost host(std::move(owned), {.capabilities = {}});
	host.movePlayhead({1, 2});
	CHECK(host.click(effect.keys).ok());
	CHECK(host.value(effect.gain_) == 0);
	host.movePlayhead({1, 1});
	CHECK(host.click(effect.keys).ok());
	CHECK(host.value(effect.gain_) == 4);
	CHECK(host.click(effect.measure).code() == ErrorCode::Unsupported);
	CHECK(host.look(effect.mode_.id).entries.empty());
	host.check();
	CHECK(clean(host));
}

void olderProject()
{
	auto owned = std::make_unique<Good>();
	const Good& effect = *owned;
	NullHost host(std::move(owned), {.schema = 1});
	host.setStoredKeys(effect.gain_.id, {{Time{0, 1}, 100.0}, {Time{1, 1}, 300.0}});
	CHECK(host.value(effect.gain_, {0, 1}) == 1);
	CHECK(host.value(effect.gain_, {1, 2}) == 2);
	const Image before = host.render({.time = {1, 2}}).image;
	CHECK(host.finishUpgrade().ok());
	CHECK(host.value(effect.gain_, {1, 2}) == 2);
	CHECK((host.render({.time = {1, 2}}).image.at({0, 0, 9, 9}) == before.at({0, 0, 9, 9})));
	CHECK(clean(host));
}

void postedChanges()
{
	const auto post = [](bool atOnce) {
		auto owned = std::make_unique<Good>();
		const Good& effect = *owned;
		std::set<Capability> capabilities;
		if (atOnce) {
			capabilities.insert(Capability::WritesAnyTime);
		}
		NullHost host(std::move(owned), {.capabilities = capabilities});
		CHECK(postChange("another", [&](Writer& writer) { return writer.set(effect.gain_, 3); }) == Posted::Gone);
		const Posted posted = postChange(host.id(), [&](Writer& writer) { return writer.set(effect.gain_, 3); });
		CHECK(posted == (atOnce ? Posted::Ran : Posted::Waiting));
		CHECK(host.value(effect.gain_) == (atOnce ? 3 : 1));
		CHECK(host.click(effect.count).ok());
		CHECK(host.value(effect.gain_) == 3);
	};
	post(true);
	post(false);
	CHECK(postChange("none", [](Writer&) { return Error::none(); }) == Posted::Gone);
}

void mistakes()
{
	CHECK(checked([](Small&) {}, ""));
	CHECK(checked([](Small& e) { e.prepares = [](Prepare& p) { p.request(Input{10}, {.time = Time{1, 1}}); return Error::none(); }; }, "readsOtherTimes"));
	CHECK(checked([](Small& e) { e.prepares = [](Prepare& p) { p.output(Rect{0, 0, 9, 9}); return Error::none(); }; }, "changesSize"));
	CHECK(checked([](Small& e) { e.prepares = [](Prepare& p) { p.passThrough(Input{12}); return Error::none(); }; }, "did not request"));
	CHECK(checked([](Small& e) { e.renders = [](const Frame& f) { return f.copy(Input{12}); }; }, "prepare did not request"));
	CHECK(checked([](Small& e) { e.renders = [](const Frame& f) { return f.kept<int>() > 0 ? Error::none() : Error::none(); }; }, "did not keep"));
	CHECK(checked([](Small& e) { e.renders = [](const Frame& f) { return f.forEachPixel([](const Place&) -> Pixel { throw std::runtime_error("odd"); }); }; }, "odd"));
	CHECK(checked([](Small& e) { e.renders = [](const Frame& f) { const Image i = f.image(kInput); return f.forEachPixel([i](const Place& at) { return i.at({at.x, at.y, at.column + 2, at.row}); }); }; }, "too small an area"));
	CHECK(checked([](Small& e) { e.renders = [](const Frame& f) { const auto t = static_cast<float>(f.time().seconds()); return f.forEachPixel([t](const Place&) { return Pixel{t, t, t, 1}; }); }; }, "variesOverTime"));
	CHECK(checked([](Small& e) { e.set = [](EffectDescriptor& d) { d.kind = EffectKind::Generator; }; e.renders = [](const Frame& f) { return f.forEachPixel([](const Place&) { return Pixel{}; }); }; }, ""));
	CHECK(checked([](Small& e) { e.set = [](EffectDescriptor& d) { d.kind = EffectKind::Transition; }; e.renders = [](const Frame& f) { return f.dissolve(kInput, kNext, f.progress()); }; }, ""));
	CHECK(checked([](Small& e) { e.set = [](EffectDescriptor& d) { d.pixelLocal = true; }; e.prepares = [](Prepare& p) { p.request(kInput, {.area = p.requested().grown(1)}); return Error::none(); }; e.renders = [](const Frame& f) { const Image i = f.image(kInput); return f.forEachPixel([i](const Place& at) { return i.at({at.x, at.y, at.column + 1, at.row}); }); }; }, "pixelLocal"));
	CHECK(checked([](Small& e) { e.prepares = [](Prepare& p) { const bool part = p.requested().width() < 60; p.dependsOn(Bytes{static_cast<std::uint8_t>(part)}); return Error::none(); }; }, "another answer for a part"));
	CHECK(checked([](Small& e) { e.prepares = [calls = std::make_shared<std::atomic<int>>(0)](Prepare& p) { p.dependsOn(Bytes{static_cast<std::uint8_t>(++*calls)}); return Error::none(); }; }, "two answers"));
	CHECK(checked([](Small& e) { e.prepares = [](Prepare&) { static_cast<void>(Time{1, 0}.seconds()); return Error::none(); }; }, "counts as 1"));
	CHECK(checked([](Small& e) { e.declares = [](Parameters& p) { p.view(1, "a", "A", {100, 50}); }; }, "makes no view for the parameter \"a\""));
	CHECK(checked([](Small& e) { e.declares = [](Parameters& p) { p.gradient(1, "a", "A"); p.curves(2, "b", "B", {}); p.levels(3, "c", "C"); }; }, ""));
	CHECK(checked([](Small& e) { e.set = [](EffectDescriptor& d) { d.key = "no good"; }; }, "letters, digits"));
	CHECK(checked([](Small& e) { e.set = [](EffectDescriptor& d) { d.name = "A name that is far too long for Adobe"; }; }, "shortName"));
	CHECK(checked([](Small& e) { e.declares = [](Parameters& p) { p.number(1, "a", "A"); p.number(1, "b", "B"); }; }, "1"));
	// The host gets an error and no exception.
	auto effect = std::make_unique<Small>();
	effect->prepares = [](Prepare&) -> Error { throw 7; };
	NullHost host(std::move(effect));
	CHECK(host.render({}).error.code() == ErrorCode::Failed);
}

void operations()
{
	const auto run = [](Alpha alpha, std::function<Error(const Frame&)> render, Point scale = {1, 1}) {
		auto effect = std::make_unique<Small>();
		effect->set = [alpha](EffectDescriptor& d) { d.alpha = alpha; };
		effect->renders = std::move(render);
		effect->prepares = [](Prepare& p) { p.request(kInput, {.area = p.areaOf(kInput)}); return Error::none(); };
		NullHost host(std::move(effect));
		host.check();
		CHECK(clean(host));
		return host.render({.scale = scale}).image;
	};
	const Picture dot = Picture::make(2, 2, [](int, int) { return Pixel{0.5F, 0, 0, 0.5F}; });
	for (const Alpha alpha : {Alpha::Premultiplied, Alpha::Straight}) {
		const Image over = run(alpha, [&](const Frame& f) { return f.over(kInput, dot, {10, 10}); });
		const Pixel under = nullhost::ramp({9.5, 9.5}, 0);
		CHECK(std::abs(over.at({0, 0, 9, 9}).r - (0.5F + under.r / 2)) < 1e-6F);
		CHECK((over.at({0, 0, 11, 9}) == nullhost::ramp({11.5, 9.5}, 0)));

		// The same place leaves the picture as it is, and a turned one keeps the corners' order.
		const Image still = run(alpha, [](const Frame& f) { return f.place(kInput, {Point{0, 0}, Point{64, 0}, Point{64, 36}, Point{0, 36}}); });
		CHECK(std::abs(still.at({0, 0, 20, 8}).g - nullhost::ramp({20.5, 8.5}, 0).g) < 1e-5F);
		const Image flipped = run(alpha, [](const Frame& f) { return f.place(kInput, {Point{64, 0}, Point{0, 0}, Point{0, 36}, Point{64, 36}}, 0.5); });
		CHECK(std::abs(flipped.at({0, 0, 20, 8}).a - 0.5F) < 1e-5F);
		const float shown = flipped.at({0, 0, 20, 8}).g;
		CHECK(std::abs((alpha == Alpha::Straight ? shown : shown * 2) - nullhost::ramp({43.5, 8.5}, 0).g) < 1e-5F);
		const Image none = run(alpha, [](const Frame& f) { return f.place(kInput, {Point{0, 0}, Point{0, 0}, Point{0, 0}, Point{0, 0}}); });
		CHECK((none.at({0, 0, 20, 8}) == Pixel{}));
	}
	const std::array<Point, 4> corners{Point{3, 2}, Point{50, 6}, Point{40, 30}, Point{8, 33}};
	const std::optional<detail::Projection> there = detail::Projection::toCorners({0, 0, 64, 36}, corners);
	CHECK(there.has_value());
	const std::array<Point, 4> from{Point{0, 0}, Point{64, 0}, Point{64, 36}, Point{0, 36}};
	for (std::size_t i = 0; there && i < 4; ++i) {
		const Point to = there->apply(from[i]).value_or(Point{});
		CHECK(std::hypot(to.x - corners[i].x, to.y - corners[i].y) < 1e-9);
		const Point back = there->inverse()->apply(to).value_or(Point{});
		CHECK(std::hypot(back.x - from[i].x, back.y - from[i].y) < 1e-9);
	}
}

void registration()
{
	CHECK(detail::effectMakers().size() == 1);
	CHECK(detail::EffectModel(detail::effectMakers().front()()).descriptor().key == "good");
}

}  // namespace

OPENGRIP_EFFECT(Good)

int main()
{
	goodEffect();
	hostWithoutKeyframes();
	olderProject();
	postedChanges();
	mistakes();
	operations();
	registration();
	return check::result("hooks");
}
