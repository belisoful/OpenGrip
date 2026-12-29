// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include <opengrip/host.hpp>
#include <opengrip/parameters.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <mutex>
#include <set>

namespace opengrip {
inline namespace v0 {

const char* toString(Capability capability)
{
	switch (capability) {
	case Capability::HostTransition: return "HostTransition";
	case Capability::Keyframes: return "Keyframes";
	case Capability::WritesAnyTime: return "WritesAnyTime";
	case Capability::AnalysisFrames: return "AnalysisFrames";
	case Capability::AnalysisOtherImages: return "AnalysisOtherImages";
	case Capability::DisabledState: return "DisabledState";
	case Capability::ChangedEntries: return "ChangedEntries";
	case Capability::PlayheadMoves: return "PlayheadMoves";
	case Capability::RowViews: return "RowViews";
	case Capability::Overlays: return "Overlays";
	case Capability::HostScene: return "HostScene";
	case Capability::Planes: return "Planes";
	case Capability::TimelineTimecode: return "TimelineTimecode";
	case Capability::ObjectTracking: return "ObjectTracking";
	}
	return "";
}

namespace detail {

namespace {

/*! What Adobe stores of a name. */
constexpr std::size_t kLongestShortName = 31;

struct Log {
	std::mutex mutex;
	std::function<void(const std::string&)> write;
	std::set<std::string> seen;
	static Log& shared()
	{
		static Log log;
		return log;
	}
};

bool isKey(std::string_view key)
{
	const auto fits = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; };
	return !key.empty() && std::all_of(key.begin(), key.end(), fits);
}

/*! The names OpenFX gives its own clips and parameters, and the prefixes of the libraries. */
bool isReservedKey(std::string_view key)
{
	constexpr std::string_view names[] = {"Source", "Output", "SourceFrom", "SourceTo", "Transition", "SourceTime", "Brush"};
	return std::find(std::begin(names), std::end(names), key) != std::end(names) || key.starts_with("ofxgrip") || key.starts_with("opengrip");
}

/*! The number of a default, for the check of its range. */
std::optional<double> numberOf(const Stored& stored)
{
	if (const double* number = std::get_if<double>(&stored)) {
		return *number;
	}
	const int* whole = std::get_if<int>(&stored);
	return whole != nullptr ? std::optional<double>(*whole) : std::nullopt;
}

bool isRange(const std::pair<double, double>& range)
{
	return std::isfinite(range.first) && std::isfinite(range.second) && range.first < range.second;
}

}  // namespace

void setLog(std::function<void(const std::string&)> log)
{
	const std::lock_guard lock(Log::shared().mutex);
	Log::shared().write = std::move(log);
	Log::shared().seen.clear();
}

void logOnce(const std::string& text)
{
	Log& log = Log::shared();
	std::function<void(const std::string&)> write;
	{
		const std::lock_guard lock(log.mutex);
		if (!log.seen.insert(text).second) {
			return;
		}
		write = log.write;
	}
	if (write) {
		write(text);
	} else {
		std::cerr << "OpenGrip: " << text << '\n';
	}
}

int ParamSpec::row(std::string_view entry) const
{
	const auto found = std::find_if(entries.begin(), entries.end(), [&](const ChoiceEntry& e) { return e.key == entry; });
	return found != entries.end() ? static_cast<int>(found - entries.begin()) : -1;
}

ParamSpec& ParamTable::add(ParameterId id, std::string key, std::string name, ParamKind kind)
{
	ParamSpec& spec = specs_.emplace_back();
	spec.id = id;
	spec.key = std::move(key);
	spec.name = std::move(name);
	spec.kind = kind;
	spec.group = group;
	return spec;
}

void ParamTable::retire(ParameterId id, std::string key)
{
	retired_.push_back({id, std::move(key)});
}

const ParamSpec* ParamTable::find(ParameterId id) const
{
	const auto found = std::find_if(specs_.begin(), specs_.end(), [id](const ParamSpec& s) { return s.id == id; });
	return found != specs_.end() ? &*found : nullptr;
}

const ParamSpec* ParamTable::find(std::string_view key) const
{
	const auto found = std::find_if(specs_.begin(), specs_.end(), [key](const ParamSpec& s) { return s.key == key; });
	return found != specs_.end() ? &*found : nullptr;
}

void ParamTable::fail(const ParamSpec& spec, const std::string& what)
{
	failures_.push_back("The parameter \"" + spec.key + "\" (" + std::to_string(spec.id) + "): " + what + ".");
}

std::vector<std::string> ParamTable::problems() const
{
	ParamTable found;
	found.failures_ = failures_;
	std::set<ParameterId> ids;
	std::set<std::string, std::less<>> keys;
	for (const Retired& old : retired_) {
		ids.insert(old.id);
		keys.insert(old.key);
	}
	for (const ParamSpec& spec : specs_) {
		// OpenGrip declares its own with a key that an author cannot use.
		const bool own = spec.id > kLastAuthorId && spec.id <= kExtraIdOffset && spec.key.starts_with("opengrip");
		if (!own && (spec.id < 1 || spec.id > kLastAuthorId)) {
			found.fail(spec, "a number runs from 1 to " + std::to_string(kLastAuthorId));
		}
		if (!ids.insert(spec.id).second) {
			found.fail(spec, "another or a retired parameter has its number");
		}
		if (!isKey(spec.key)) {
			found.fail(spec, "a key has letters, digits, and _");
		} else if (!own && isReservedKey(spec.key)) {
			found.fail(spec, "its key is reserved");
		}
		if (!keys.insert(spec.key).second) {
			found.fail(spec, "another or a retired parameter has its key");
		}
		if (spec.name.empty()) {
			found.fail(spec, "it has no name");
		}
		if ((spec.shortName.empty() ? spec.name : spec.shortName).size() > kLongestShortName) {
			found.fail(spec, "a name over 31 bytes needs a shortName of 31 at most");
		}
		if (spec.range && !isRange(*spec.range)) {
			found.fail(spec, "its range has no size");
		}
		if (spec.slider && !isRange(*spec.slider)) {
			found.fail(spec, "its slider has no size");
		}
		if (spec.range && spec.slider && (spec.slider->first < spec.range->first || spec.slider->second > spec.range->second)) {
			found.fail(spec, "its slider leaves its range");
		}
		if (const std::optional<double> start = numberOf(spec.defaultValue); start && spec.range && !(*start >= spec.range->first && *start <= spec.range->second)) {
			found.fail(spec, "its default is outside its range");
		}
		if (spec.kind == ParamKind::Choice) {
			std::set<std::string> entries;
			for (const ChoiceEntry& entry : spec.entries) {
				if (entry.key.empty() || !entries.insert(entry.key).second) {
					found.fail(spec, "each entry of a menu needs a key of its own");
				}
			}
			if (spec.entries.empty()) {
				found.fail(spec, "its menu has no entry");
			}
		}
		for (const std::optional<Size>& size : {spec.control}) {
			if (size && !(size->width >= 1 && size->height >= 1)) {
				found.fail(spec, "its view has no size");
			}
		}
	}
	return found.failures_;
}

}  // namespace detail

ParamBuilder<PercentParam> Parameters::percent(ParameterId id, std::string key, std::string name)
{
	return make<PercentParam>(id, std::move(key), std::move(name), 0.0).range(0, 1);
}

ParamBuilder<ChoiceParam> Parameters::choice(ParameterId id, std::string key, std::string name, std::vector<ChoiceEntry> entries)
{
	detail::ParamSpec& spec = table_.add(id, std::move(key), std::move(name), ParamKind::Choice);
	spec.entries = std::move(entries);
	spec.defaultValue = 0;
	return {table_, spec};
}

ParamBuilder<CurvesParam> Parameters::curves(ParameterId id, std::string key, std::string name, std::vector<CurveChannel> channels)
{
	detail::ParamSpec& spec = table_.add(id, std::move(key), std::move(name), ParamKind::Curves);
	spec.channels = std::move(channels);
	spec.defaultValue = detail::store<Curves>(Curves());
	return {table_, spec};
}

ParamBuilder<ViewParam> Parameters::view(ParameterId id, std::string key, std::string name, Size size)
{
	detail::ParamSpec& spec = table_.add(id, std::move(key), std::move(name), ParamKind::View);
	spec.control = size;
	return {table_, spec};
}

ParamBuilder<GroupParam> Parameters::group(ParameterId id, std::string key, std::string name, const std::function<void()>& contents)
{
	detail::ParamSpec& spec = table_.add(id, std::move(key), std::move(name), ParamKind::Group);
	const ParameterId outer = std::exchange(table_.group, id);
	contents();
	table_.group = outer;
	return {table_, spec};
}

}  // namespace v0
}  // namespace opengrip
