// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  parameters.hpp
	@brief The parameters of an effect: their handles, their declaration, and the form a value has on its way to a
	       host.
*/
#pragma once

#include <opengrip/saved.hpp>
#include <opengrip/tools.hpp>
#include <opengrip/values.hpp>

#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace opengrip {
inline namespace v0 {

using ParameterId = std::uint32_t;
enum class ParamKind { Number, Percent, Integer, Angle, Toggle, Choice, Color, ColorAlpha, Point, Point3, Text, Font, Path, Curves, Gradient, Levels, Custom, Image, Button, View, Group };

/*! A declared parameter. `Value` is what a read gives. */
template <typename V, ParamKind K>
struct Param {
	using Value = V;
	static constexpr ParamKind kKind = K;
	ParameterId id{0};
};
using NumberParam = Param<double, ParamKind::Number>;
using PercentParam = Param<double, ParamKind::Percent>;     /*!< A fraction, shown as a percentage. */
using IntegerParam = Param<int, ParamKind::Integer>;
using AngleParam = Param<double, ParamKind::Angle>;         /*!< Degrees, counterclockwise. */
using ToggleParam = Param<bool, ParamKind::Toggle>;
using ChoiceParam = Param<std::string, ParamKind::Choice>;  /*!< The key of the entry. */
using ColorParam = Param<RGB, ParamKind::Color>;
using ColorAlphaParam = Param<RGBA, ParamKind::ColorAlpha>;
using PointParam = Param<Point, ParamKind::Point>;
using Point3Param = Param<Point3, ParamKind::Point3>;
using TextParam = Param<std::string, ParamKind::Text>;
using FontParam = Param<std::string, ParamKind::Font>;      /*!< The family's name. Empty is the system's font. */
using PathParam = Param<Path, ParamKind::Path>;
using CurvesParam = Param<Curves, ParamKind::Curves>;
using GradientParam = Param<Gradient, ParamKind::Gradient>;
using LevelsParam = Param<Levels, ParamKind::Levels>;
template <Saved T>
using CustomParam = Param<T, ParamKind::Custom>;
using ImageParam = Param<void, ParamKind::Image>;
using ButtonParam = Param<void, ParamKind::Button>;
using ViewParam = Param<void, ParamKind::View>;             /*!< A row that shows a view and holds no value. */
using GroupParam = Param<void, ParamKind::Group>;

struct ChoiceEntry {
	std::string key, name;
	friend bool operator==(const ChoiceEntry&, const ChoiceEntry&) = default;
};

/*! The numbers of parameters. Section 5 of `Docs/API.md` has the table. They never change. */
inline constexpr ParameterId kLastAuthorId = 4900;
inline constexpr ParameterId kProgressId = 4901;
inline constexpr ParameterId kNextImageId = 4902;
/*! The extra parameter that Adobe needs has the parameter's number plus this. */
inline constexpr ParameterId kExtraIdOffset = 5000;

namespace detail {

/*! A value between an effect and an adapter, in the conventions of section 3. A menu is its row. A path, curves, a
    gradient, levels, and a custom value are the bytes of section 12. */
using Stored = std::variant<std::monostate, bool, int, double, Point, Point3, RGB, RGBA, std::string, Bytes>;

/*! Writes a line for the author, once for each text. */
void logOnce(const std::string& text);
/*! Replaces where the lines go. Null brings back the standard error. */
void setLog(std::function<void(const std::string&)> log);

struct ParamSpec {
	ParameterId id{0};
	std::string key;
	std::string name;
	std::string shortName;
	std::string hint;
	ParamKind kind{ParamKind::Number};
	/*! A point's is a fraction of the image. */
	Stored defaultValue;
	Stored valueInOldProjects;
	std::optional<std::pair<double, double>> range;
	std::optional<std::pair<double, double>> slider;
	std::optional<int> decimals;
	bool animates{true};
	bool hidden{false};
	bool collapsed{false};
	bool fallsBackToInput{false};
	std::optional<Size> control;
	std::vector<ChoiceEntry> entries;
	std::vector<CurveChannel> channels;
	/*! The group it is in, or 0. */
	ParameterId group{0};
	/*! The bytes between two keyframes of a custom value. */
	std::function<Bytes(const Bytes&, const Bytes&, double)> between;
	/*! The row of a menu's entry, or -1. */
	int row(std::string_view entry) const;
};

/*! The declared parameters, in their order. */
class ParamTable {
public:
	ParamSpec& add(ParameterId id, std::string key, std::string name, ParamKind kind);
	void retire(ParameterId id, std::string key);
	const ParamSpec* find(ParameterId id) const;
	const ParamSpec* find(std::string_view key) const;
	const std::deque<ParamSpec>& specs() const { return specs_; }
	void fail(const ParamSpec& spec, const std::string& what);
	/*! What the declaration does wrong, a line for each. */
	std::vector<std::string> problems() const;
	/*! The group that new parameters go into. */
	ParameterId group{0};

private:
	std::deque<ParamSpec> specs_;
	struct Retired {
		ParameterId id;
		std::string key;
	};
	std::vector<Retired> retired_;
	std::vector<std::string> failures_;
};

template <typename V>
Stored store(const V& value)
{
	if constexpr (requires { { value.encode() } -> std::same_as<Bytes>; }) {
		return value.encode();
	} else if constexpr (Saved<V>) {
		return encodeSaved<V>(value);
	} else {
		return Stored(value);
	}
}

template <typename V>
std::optional<V> load(const Stored& stored)
{
	if constexpr (requires(V& out, const Bytes& bytes) { V::decode(bytes, out).ok(); }) {
		V out;
		const Bytes* bytes = std::get_if<Bytes>(&stored);
		return bytes != nullptr && V::decode(*bytes, out).ok() ? std::optional<V>(std::move(out)) : std::nullopt;
	} else if constexpr (Saved<V>) {
		const Bytes* bytes = std::get_if<Bytes>(&stored);
		return bytes != nullptr ? decodeSaved<V>(*bytes) : std::nullopt;
	} else {
		const V* value = std::get_if<V>(&stored);
		return value != nullptr ? std::optional<V>(*value) : std::nullopt;
	}
}

/*! A value as a handle's read gives it. What the host cannot give, what is damaged, and a menu's row past the last
    entry read as the default, and the log says so once. */
template <typename Handle>
typename Handle::Value loadAs(const Stored& stored, const ParamSpec& spec)
{
	using V = typename Handle::Value;
	if constexpr (Handle::kKind == ParamKind::Choice) {
		const int* row = std::get_if<int>(&stored);
		if (row != nullptr && *row >= 0 && *row < static_cast<int>(spec.entries.size())) {
			return spec.entries[static_cast<std::size_t>(*row)].key;
		}
		logOnce("The menu \"" + spec.key + "\" has no entry " + (row != nullptr ? std::to_string(*row) : std::string("here")) + ". Its default stands in.");
		const int* first = std::get_if<int>(&spec.defaultValue);
		return spec.entries.empty() ? std::string() : spec.entries[static_cast<std::size_t>(first != nullptr ? *first : 0)].key;
	} else {
		if (std::optional<V> value = load<V>(stored)) {
			return *std::move(value);
		}
		if (!std::holds_alternative<std::monostate>(stored)) {
			logOnce("The parameter \"" + spec.key + "\" holds data that this version cannot read. Its default stands in.");
		}
		if constexpr (Handle::kKind != ParamKind::Point) {
			if (std::optional<V> value = load<V>(spec.defaultValue)) {
				return *std::move(value);
			}
		}
		return V{};
	}
}

/*! A handle's value on its way to the host. A number is brought into its range. Nothing for an entry the menu does
    not have. */
template <typename Handle>
std::optional<Stored> storeAs(const typename Handle::Value& value, const ParamSpec& spec)
{
	if constexpr (Handle::kKind == ParamKind::Choice) {
		const int row = spec.row(value);
		return row >= 0 ? std::optional<Stored>(row) : std::nullopt;
	} else if constexpr (std::same_as<typename Handle::Value, double> || std::same_as<typename Handle::Value, int>) {
		if (!spec.range) {
			return Stored(value);
		}
		// A number that is none becomes the low end.
		const double wanted = static_cast<double>(value);
		const double inside = wanted >= spec.range->first ? (wanted <= spec.range->second ? wanted : spec.range->second) : spec.range->first;
		return Stored(static_cast<typename Handle::Value>(inside));
	} else {
		return store<typename Handle::Value>(value);
	}
}

template <typename Handle>
concept RangedHandle = Handle::kKind == ParamKind::Number || Handle::kKind == ParamKind::Percent || Handle::kKind == ParamKind::Integer;
template <typename Handle>
concept ValueHandle = !std::is_void_v<typename Handle::Value>;

}  // namespace detail

/*! Sets the details, and converts to the handle. A detail that the type does not have does not compile. */
template <typename Handle>
class ParamBuilder {
public:
	ParamBuilder(detail::ParamTable& table, detail::ParamSpec& spec) : table_(&table), spec_(&spec) {}
	operator Handle() const { return Handle{spec_->id}; }  // NOLINT(google-explicit-constructor)

	/*! The value of a new effect. A point takes a fraction of the image, and a menu takes a key. */
	template <typename V>
		requires detail::ValueHandle<Handle>
	ParamBuilder& defaultValue(V value) { spec_->defaultValue = stored(std::move(value)); return *this; }
	/*! What a project from before this parameter gets, where the default would change its picture. */
	template <typename V>
		requires detail::ValueHandle<Handle>
	ParamBuilder& valueInOldProjects(V value) { spec_->valueInOldProjects = stored(std::move(value)); return *this; }
	ParamBuilder& range(double low, double high) requires detail::RangedHandle<Handle> { spec_->range = {low, high}; return *this; }
	ParamBuilder& slider(double low, double high) requires detail::RangedHandle<Handle> { spec_->slider = {low, high}; return *this; }
	ParamBuilder& decimals(int count) requires detail::RangedHandle<Handle> { spec_->decimals = count; return *this; }
	ParamBuilder& animates(bool on) requires detail::ValueHandle<Handle> { spec_->animates = on; return *this; }
	ParamBuilder& hidden() { spec_->hidden = true; return *this; }
	ParamBuilder& collapsed() requires(Handle::kKind == ParamKind::Group) { spec_->collapsed = true; return *this; }
	/*! For Adobe, when the name is longer than 31 bytes. */
	ParamBuilder& shortName(std::string name) { spec_->shortName = std::move(name); return *this; }
	ParamBuilder& hint(std::string text) { spec_->hint = std::move(text); return *this; }
	/*! The effect makes the control, in `Effect::control`. */
	ParamBuilder& control(Size size) requires(Handle::kKind == ParamKind::Custom) { spec_->control = size; return *this; }
	/*! Without a chosen image, the parameter gives the effect's own input. */
	ParamBuilder& fallsBackToInput() requires(Handle::kKind == ParamKind::Image) { spec_->fallsBackToInput = true; return *this; }

private:
	template <typename V>
	detail::Stored stored(V value)
	{
		if constexpr (Handle::kKind == ParamKind::Choice) {
			const int row = spec_->row(value);
			if (row < 0) {
				table_->fail(*spec_, "its menu has no entry \"" + std::string(value) + "\"");
			}
			return row < 0 ? 0 : row;
		} else {
			return detail::store<typename Handle::Value>(static_cast<typename Handle::Value>(std::move(value)));
		}
	}
	detail::ParamTable* table_;
	detail::ParamSpec* spec_;
};

/*! Receives the declarations, in the order the parameters show. */
class Parameters {
public:
	explicit Parameters(detail::ParamTable& table) : table_(table) {}

	ParamBuilder<NumberParam> number(ParameterId id, std::string key, std::string name) { return make<NumberParam>(id, std::move(key), std::move(name), 0.0); }
	ParamBuilder<PercentParam> percent(ParameterId id, std::string key, std::string name);
	ParamBuilder<IntegerParam> integer(ParameterId id, std::string key, std::string name) { return make<IntegerParam>(id, std::move(key), std::move(name), 0); }
	ParamBuilder<AngleParam> angle(ParameterId id, std::string key, std::string name) { return make<AngleParam>(id, std::move(key), std::move(name), 0.0); }
	ParamBuilder<ToggleParam> toggle(ParameterId id, std::string key, std::string name) { return make<ToggleParam>(id, std::move(key), std::move(name), false); }
	/*! A project saves the row, so a release only appends entries. */
	ParamBuilder<ChoiceParam> choice(ParameterId id, std::string key, std::string name, std::vector<ChoiceEntry> entries);
	ParamBuilder<ColorParam> color(ParameterId id, std::string key, std::string name) { return make<ColorParam>(id, std::move(key), std::move(name), RGB{}); }
	ParamBuilder<ColorAlphaParam> colorAlpha(ParameterId id, std::string key, std::string name) { return make<ColorAlphaParam>(id, std::move(key), std::move(name), RGBA{}); }
	ParamBuilder<PointParam> point(ParameterId id, std::string key, std::string name) { return make<PointParam>(id, std::move(key), std::move(name), Point{0.5, 0.5}); }
	ParamBuilder<Point3Param> point3(ParameterId id, std::string key, std::string name) { return make<Point3Param>(id, std::move(key), std::move(name), Point3{}); }
	ParamBuilder<TextParam> text(ParameterId id, std::string key, std::string name) { return make<TextParam>(id, std::move(key), std::move(name), std::string()); }
	ParamBuilder<FontParam> font(ParameterId id, std::string key, std::string name) { return make<FontParam>(id, std::move(key), std::move(name), std::string()); }
	ParamBuilder<PathParam> path(ParameterId id, std::string key, std::string name) { return make<PathParam>(id, std::move(key), std::move(name), Path()); }
	ParamBuilder<CurvesParam> curves(ParameterId id, std::string key, std::string name, std::vector<CurveChannel> channels);
	ParamBuilder<GradientParam> gradient(ParameterId id, std::string key, std::string name) { return make<GradientParam>(id, std::move(key), std::move(name), Gradient()); }
	ParamBuilder<LevelsParam> levels(ParameterId id, std::string key, std::string name) { return make<LevelsParam>(id, std::move(key), std::move(name), Levels()); }
	template <Saved T>
	ParamBuilder<CustomParam<T>> custom(ParameterId id, std::string key, std::string name)
	{
		detail::ParamSpec& spec = table_.add(id, std::move(key), std::move(name), ParamKind::Custom);
		spec.defaultValue = detail::store<T>(T{});
		spec.between = &detail::betweenSaved<T>;
		return {table_, spec};
	}
	ParamBuilder<ImageParam> image(ParameterId id, std::string key, std::string name) { return make<ImageParam>(id, std::move(key), std::move(name)); }
	ParamBuilder<ButtonParam> button(ParameterId id, std::string key, std::string name) { return make<ButtonParam>(id, std::move(key), std::move(name)); }
	ParamBuilder<ViewParam> view(ParameterId id, std::string key, std::string name, Size size);
	ParamBuilder<GroupParam> group(ParameterId id, std::string key, std::string name, const std::function<void()>& contents);
	/*! An earlier release had this parameter. Nothing uses its number or key again. */
	void retired(ParameterId id, std::string key) { table_.retire(id, std::move(key)); }

private:
	template <typename Handle, typename V>
	ParamBuilder<Handle> make(ParameterId id, std::string key, std::string name, const V& start)
	{
		detail::ParamSpec& spec = table_.add(id, std::move(key), std::move(name), Handle::kKind);
		spec.defaultValue = detail::store<V>(start);
		return {table_, spec};
	}
	template <typename Handle>
	ParamBuilder<Handle> make(ParameterId id, std::string key, std::string name) { return {table_, table_.add(id, std::move(key), std::move(name), Handle::kKind)}; }
	detail::ParamTable& table_;
};

}  // namespace v0
}  // namespace opengrip
