// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include <opengrip/detail/model.hpp>

#include <algorithm>
#include <set>

namespace opengrip {
inline namespace v0 {
namespace detail {

namespace {

/*! What Adobe stores of a name. */
constexpr std::size_t kLongestShortName = 31;

bool isKey(std::string_view key)
{
	return !key.empty() && std::all_of(key.begin(), key.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; });
}

}  // namespace

std::string stateKey(const std::string& entry)
{
	return "opengrip.state." + entry;
}

std::string recordsKey(const std::string& analysis)
{
	return "opengrip.records." + analysis;
}

EffectModel::EffectModel(std::unique_ptr<Effect> effect) : effect_(std::move(effect))
{
	const Error error = guarded([&] {
		effect_->setup(descriptor_);
		Parameters params(params_);
		effect_->declare(params);
		return Error::none();
	});
	if (descriptor_.kind == EffectKind::Transition) {
		Parameters params(params_);
		params.image(kNextImageId, "opengrip_next", "Next Image");
		params.percent(kProgressId, "opengrip_progress", "Transition Completion");
	}
	if (error) {
		problems_.push_back("setup or declare failed: " + (error.detail().empty() ? error.message() : error.detail()));
	}
	for (const Part* part : descriptor_.parts) {
		if (const auto* kernel = dynamic_cast<const Kernel*>(part)) {
			kernels_.push_back(kernel);
		} else if (const auto* analysis = dynamic_cast<const Analysis*>(part)) {
			analyses_.push_back(analysis);
		} else if (const auto* entry = dynamic_cast<const StateEntryBase*>(part)) {
			entries_.push_back(entry);
		} else if (const auto* linear = dynamic_cast<const LinearLight*>(part)) {
			linearLight_ = linear;
		}
	}
	if (linearLight_ != nullptr) {
		Parameters params(params_);
		params.choice(linearLight_->menu(), linearLight_->key(), "Color Space", {{"automatic", "Automatic"}, {"srgb", "sRGB"}, {"rec709", "Rec. 709"}, {"linear", "Linear"}}).animates(false);
	}
	check();
}

void EffectModel::check()
{
	const std::vector<std::string> params = params_.problems();
	problems_.insert(problems_.end(), params.begin(), params.end());
	const auto require = [this](bool met, const std::string& text) {
		if (!met) {
			problems_.push_back("The effect \"" + descriptor_.key + "\": " + text + ".");
		}
	};
	require(isKey(descriptor_.key), "a key has letters, digits, and _");
	require(!descriptor_.name.empty(), "it has no name");
	require((descriptor_.shortName.empty() ? descriptor_.name : descriptor_.shortName).size() <= kLongestShortName, "a name over 31 bytes needs a shortName of 31 at most");
	require(descriptor_.version.major <= 127 && descriptor_.version.minor <= 15 && descriptor_.version.patch <= 15, "a version goes up to 127.15.15");
	require(descriptor_.schema >= 1, "a schema starts at 1");
	require(descriptor_.ids.openfxMajor >= 1, "openfxMajor starts at 1");
	require(descriptor_.ids.adobe.size() <= kLongestShortName, "ids.adobe has 31 bytes at most");
	std::set<std::string> keys;
	for (const Analysis* analysis : analyses_) {
		require(isKey(analysis->key()) && keys.insert(analysis->key()).second, "each analysis needs a key of its own");
	}
	keys.clear();
	for (const StateEntryBase* entry : entries_) {
		require(isKey(entry->key()) && keys.insert(entry->key()).second, "each saved entry needs a key of its own");
	}
}

Error EffectModel::changed(const Context& context, Access& access, ParameterId id) const
{
	return guarded([&] {
		Change change(context, access, id);
		return effect_->changed(change);
	});
}

void EffectModel::refresh(const Context& context, Access& access) const
{
	const Error error = guarded([&] {
		Panel panel(context, access);
		effect_->refresh(panel);
		return Error::none();
	});
	if (error) {
		logOnce("refresh failed: " + error.detail());
	}
}

Error EffectModel::prepare(const Context& context, const AreaSource& areas, Plan& plan) const
{
	plan = {};
	const Error error = guarded([&] {
		Prepare prepare(context, descriptor_, areas, plan);
		return effect_->prepare(prepare);
	});
	return error || plan.mistake.empty() ? error : Error::make(ErrorCode::WrongHook, "The effect failed.", plan.mistake);
}

Error EffectModel::render(const Context& context, Plan& plan, const Device& device) const
{
	return guarded([&] {
		if (plan.passThrough) {
			return device.copy(*plan.passThrough);
		}
		plan.finish();
		return effect_->render(Frame(context, plan, device));
	});
}

Error EffectModel::overlay(Overlay& overlay) const
{
	return guarded([&] { return effect_->overlay(overlay), Error::none(); });
}

std::unique_ptr<View> EffectModel::control(ParameterId id, ControlValues& values) const
{
	std::unique_ptr<View> view;
	if (const Error error = guarded([&] { return view = effect_->control(id, values), Error::none(); })) {
		logOnce("control failed: " + error.detail());
	}
	return view;
}

Error EffectModel::ended(AnalysisPass& pass, const Context& context, Access& access)
{
	return guarded([&] {
		Writer writer(context, access);
		return pass.ended(writer);
	});
}

Error EffectModel::upgrade(int fromSchema, const Context& context, std::optional<Time> at, Upgrade::Written& written) const
{
	return guarded([&] {
		Upgrade values(context, at, written);
		return effect_->upgrade(fromSchema, values);
	});
}

void EffectModel::renamed(const EffectId& from, const EffectId& to) const
{
	for (const Part* part : descriptor_.parts) {
		part->renamed(from, to);
	}
}

void EffectModel::ended(const EffectId& effect) const
{
	for (const Part* part : descriptor_.parts) {
		part->ended(effect);
	}
}

Stored UpgradedReader::read(const ParamSpec& spec, std::optional<Time> at) const
{
	const std::lock_guard lock(mutex_);
	auto made = std::find_if(made_.begin(), made_.end(), [&](const auto& one) { return one.first == at; });
	if (made == made_.end()) {
		Upgrade::Written written;
		if (const Error error = model_.upgrade(schema_, context_, at, written)) {
			logOnce("upgrade failed, so the old values stand: " + error.detail());
			written.clear();
		}
		made_.emplace_back(at, std::move(written));
		made = std::prev(made_.end());
	}
	const auto found = made->second.find(spec.id);
	return found != made->second.end() ? found->second : context_.reader->read(spec, at);
}

Error writeUpgrade(const EffectModel& model, int fromSchema, const Context& context, Access& access)
{
	std::set<Time> times;
	for (const ParamSpec& spec : model.params().specs()) {
		for (const Time time : context.reader->keyTimes(spec)) {
			times.insert(time);
		}
	}
	// Every value is worked out before the first write, because a write changes what upgrade reads.
	Upgrade::Written once;
	if (Error error = model.upgrade(fromSchema, context, std::nullopt, once)) {
		return error;
	}
	std::map<ParameterId, std::vector<std::pair<Time, Stored>>> keys;
	for (const Time time : times) {
		Upgrade::Written written;
		if (Error error = model.upgrade(fromSchema, context, time, written)) {
			return error;
		}
		for (const auto& [id, value] : written) {
			keys[id].emplace_back(time, value);
		}
	}
	Error problem = Error::none();
	for (const auto& [id, value] : once) {
		const auto animated = keys.find(id);
		const bool moves = animated != keys.end() && context.spec(id).animates && std::any_of(animated->second.begin(), animated->second.end(), [&](const auto& key) { return key.second != animated->second.front().second; });
		if (Error error = moves ? access.writeKeys(context.spec(id), animated->second) : access.write(context.spec(id), animated != keys.end() ? animated->second.front().second : value)) {
			problem = error;
		}
	}
	return problem;
}

}  // namespace detail
}  // namespace v0
}  // namespace opengrip
