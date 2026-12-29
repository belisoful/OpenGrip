// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "Check.hpp"

#include <opengrip/host.hpp>
#include <opengrip/parameters.hpp>

#include <ofxgrip/core/FlatType.hpp>

#include <limits>

using namespace opengrip;

namespace {

struct Note {
	static constexpr std::uint16_t kVersion = 2;
	double amount{0};
	std::string text;
	bool operator==(const Note&) const = default;
	void encode(ByteWriter& writer) const
	{
		writer.f64(amount);
		writer.text(text);
	}
	static bool decode(ByteReader& reader, std::uint16_t version, Note& out) { return reader.f64(out.amount) && (version < 2 || reader.text(out.text)); }
	static Note interpolate(const Note& a, const Note& b, double t) { return {a.amount + (b.amount - a.amount) * t, a.text}; }
};
/*! The same type as the host library's own stored form takes it. */
struct ToolNote {
	static constexpr std::uint16_t kVersion = 2;
	double amount{0};
	std::string text;
	bool operator==(const ToolNote&) const = default;
	void encode(tools::ByteWriter& writer) const
	{
		writer.f64(amount);
		writer.str(text);
	}
	static bool decode(tools::ByteReader& reader, std::uint16_t, ToolNote& out) { return reader.f64(out.amount) && reader.str(out.text); }
};

std::vector<std::string> problemsOf(const std::function<void(Parameters&)>& declare)
{
	detail::ParamTable table;
	Parameters params(table);
	declare(params);
	return table.problems();
}

void declarations()
{
	CHECK(problemsOf([](Parameters& p) {
		p.number(1, "amount", "Amount").range(0, 10).slider(0, 1).defaultValue(0.5);
		p.group(2, "more", "More", [&] { p.toggle(4900, "on", "On").defaultValue(true); }).collapsed();
		p.choice(3, "mode", "Mode", {{"a", "A"}, {"b", "B"}}).defaultValue("b");
		p.retired(5, "old");
	}).empty());
	const auto one = [](const std::function<void(Parameters&)>& declare) { return problemsOf(declare).size() == 1; };
	CHECK(one([](Parameters& p) { p.number(0, "a", "A"); }));
	CHECK(one([](Parameters& p) { p.number(4901, "a", "A"); }));
	CHECK(one([](Parameters& p) { p.number(1, "a", "A"); p.number(1, "b", "B"); }));
	CHECK(one([](Parameters& p) { p.number(1, "a", "A"); p.number(2, "a", "B"); }));
	CHECK(one([](Parameters& p) { p.retired(1, "a"); p.number(1, "b", "B"); }));
	CHECK(one([](Parameters& p) { p.retired(1, "a"); p.number(2, "a", "B"); }));
	CHECK(one([](Parameters& p) { p.number(1, "two words", "A"); }));
	CHECK(one([](Parameters& p) { p.image(1, "Source", "A"); }));
	CHECK(one([](Parameters& p) { p.number(1, "opengrip_x", "A"); }));
	CHECK(one([](Parameters& p) { p.number(1, "a", std::string(32, 'n')); }));
	CHECK(problemsOf([](Parameters& p) { p.number(1, "a", std::string(32, 'n')).shortName("n"); }).empty());
	CHECK(one([](Parameters& p) { p.number(1, "a", "A").range(1, 1).defaultValue(1); }));
	CHECK(one([](Parameters& p) { p.number(1, "a", "A").range(0, 1).slider(0, 2); }));
	CHECK(one([](Parameters& p) { p.number(1, "a", "A").range(1, 2); }));
	CHECK(one([](Parameters& p) { p.choice(1, "a", "A", {{"x", "X"}, {"x", "Y"}}); }));
	CHECK(one([](Parameters& p) { p.choice(1, "a", "A", {}); }));
	CHECK(one([](Parameters& p) { p.choice(1, "a", "A", {{"x", "X"}}).defaultValue("y"); }));
}

void menus()
{
	detail::ParamTable table;
	Parameters params(table);
	const ChoiceParam mode = params.choice(1, "mode", "Mode", {{"a", "A"}, {"b", "B"}}).defaultValue("b");
	const detail::ParamSpec& spec = *table.find(mode.id);
	std::vector<std::string> lines;
	detail::setLog([&](const std::string& line) { lines.push_back(line); });
	CHECK(detail::loadAs<ChoiceParam>(detail::Stored(0), spec) == "a");
	CHECK(lines.empty());
	// A newer release saved a third entry.
	CHECK(detail::loadAs<ChoiceParam>(detail::Stored(2), spec) == "b");
	CHECK(detail::loadAs<ChoiceParam>(detail::Stored(2), spec) == "b");
	CHECK(detail::loadAs<ChoiceParam>(detail::Stored(-1), spec) == "b");
	CHECK(lines.size() == 2);
	detail::setLog({});
	CHECK(std::get<int>(*detail::storeAs<ChoiceParam>("b", spec)) == 1);
	CHECK(!detail::storeAs<ChoiceParam>("c", spec));
}

void ranges()
{
	detail::ParamTable table;
	Parameters params(table);
	const PercentParam part = params.percent(1, "part", "Part");
	const IntegerParam count = params.integer(2, "count", "Count").range(1, 64).defaultValue(4);
	const auto number = [&](double v) { return std::get<double>(*detail::storeAs<PercentParam>(v, *table.find(part.id))); };
	CHECK(number(0.25) == 0.25);
	CHECK(number(7) == 1);
	CHECK(number(-7) == 0);
	CHECK(number(std::numeric_limits<double>::quiet_NaN()) == 0);
	CHECK(std::get<int>(*detail::storeAs<IntegerParam>(99, *table.find(count.id))) == 64);
	CHECK(detail::loadAs<IntegerParam>({}, *table.find(count.id)) == 4);
}

void customValues()
{
	const Note note{2.5, "hi"};
	const Bytes data = detail::encodeSaved(note);
	CHECK(detail::decodeSaved<Note>(data) == note);
	// The bytes are those of the host library's own form, so a preset opens there.
	const ToolNote same{2.5, "hi"};
	CHECK(tools::FlatTypeOf<ToolNote>().flatten(&same) == data);
	// An older version still opens. A newer one does not.
	Bytes old;
	ByteWriter(old).f64(4);
	CHECK(detail::decodeSaved<Note>(detail::wrapSaved(1, old)) == Note{4, ""});
	CHECK(!detail::decodeSaved<Note>(detail::wrapSaved(3, old)));
	// Bytes that `decode` leaves over make the data unreadable.
	CHECK(!detail::decodeSaved<Note>(detail::wrapSaved(1, {0, 0, 0, 0, 0, 0, 0, 0, 9})));
	for (std::size_t length = 0; length < data.size(); ++length) {
		CHECK(!detail::decodeSaved<Note>(std::span(data).first(length)));
	}
	for (std::size_t place = 0; place < data.size(); ++place) {
		Bytes damaged = data;
		damaged[place] ^= 0x10;
		CHECK(!detail::decodeSaved<Note>(damaged));
	}
	CHECK(detail::decodeSaved<Note>(detail::betweenSaved<Note>(data, detail::encodeSaved(Note{4.5, "x"}), 0.5)) == Note{3.5, "hi"});
}

void toolValues()
{
	detail::ParamTable table;
	Parameters params(table);
	const PathParam path = params.path(1, "path", "Path");
	const LevelsParam levels = params.levels(2, "levels", "Levels");
	const CurvesParam curves = params.curves(3, "curves", "Curves", {{"luma", "Luma"}});
	const GradientParam gradient = params.gradient(4, "gradient", "Gradient");
	CHECK(table.problems().empty());
	const auto opens = [&](auto handle, const char* form) {
		using Handle = decltype(handle);
		const detail::ParamSpec& spec = *table.find(handle.id);
		const Bytes& bytes = std::get<Bytes>(spec.defaultValue);
		return std::string(bytes.begin(), bytes.begin() + 4) == form && detail::load<typename Handle::Value>(spec.defaultValue).has_value();
	};
	CHECK(opens(path, "OGPD"));
	CHECK(opens(levels, "OGHL"));
	CHECK(opens(curves, "OGCS"));
	CHECK(opens(gradient, "OGGR"));
}

void hosts()
{
	const int extra = 5;
	const Host host({"Test", "1", {Capability::Keyframes}, [&](const void* type) { return type == detail::typeKey<int>() ? &extra : nullptr; }});
	CHECK(host.has(Capability::Keyframes));
	CHECK(!host.has(Capability::Planes));
	CHECK(host.extension<int>() == &extra);
	CHECK(host.extension<float>() == nullptr);
}

}  // namespace

int main()
{
	declarations();
	menus();
	ranges();
	customValues();
	toolValues();
	hosts();
	return check::result("parameters");
}
