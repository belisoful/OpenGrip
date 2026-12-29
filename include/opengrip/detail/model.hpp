// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  model.hpp
	@brief One effect as an adapter uses it: its statements, and its hooks with their rules.
*/
#pragma once

#include <opengrip/opengrip.hpp>

namespace opengrip {
inline namespace v0 {
namespace detail {

/*! The key of the bytes an adapter saves for a `StateEntry`, and for an analysis. */
std::string stateKey(const std::string& entry);
std::string recordsKey(const std::string& analysis);

/*! The one object of an effect, for the life of the binary. Every hook is safe on several threads. */
class EffectModel {
public:
	/*! Runs `setup` and `declare`. */
	explicit EffectModel(std::unique_ptr<Effect> effect);

	const EffectDescriptor& descriptor() const { return descriptor_; }
	const ParamTable& params() const { return params_; }
	/*! The parameters an adapter declares in a transition without the host's own, and what it shows for them. */
	const ParamSpec& progress() const { return *params_.find(kProgressId); }
	const ParamSpec& nextImage() const { return *params_.find(kNextImageId); }
	/*! Whether a parameter is one of these two. */
	static bool isOwn(const ParamSpec& spec) { return spec.id > kLastAuthorId; }
	/*! What the statements do wrong, a line for each. An adapter does not offer an effect that has any. */
	const std::vector<std::string>& problems() const { return problems_; }

	const std::vector<const Kernel*>& kernels() const { return kernels_; }
	const std::vector<const Analysis*>& analyses() const { return analyses_; }
	const std::vector<const StateEntryBase*>& entries() const { return entries_; }
	const LinearLight* linearLight() const { return linearLight_; }

	Error changed(const Context& context, Access& access, ParameterId id) const;
	void refresh(const Context& context, Access& access) const;
	/*! The plan of the effect's kind, then `prepare`. A mistake of the hook is an error. */
	Error prepare(const Context& context, const AreaSource& areas, Plan& plan) const;
	/*! `finish` was not called on the plan. */
	Error render(const Context& context, Plan& plan, const Device& device) const;
	Error overlay(Overlay& overlay) const;
	std::unique_ptr<View> control(ParameterId id, ControlValues& values) const;
	/*! Runs the pass's end. */
	static Error ended(AnalysisPass& pass, const Context& context, Access& access);
	/*! The new values of a project from an older schema, at a time. */
	Error upgrade(int fromSchema, const Context& context, std::optional<Time> at, Upgrade::Written& written) const;

	void renamed(const EffectId& from, const EffectId& to) const;
	void ended(const EffectId& effect) const;

private:
	void check();
	std::unique_ptr<Effect> effect_;
	EffectDescriptor descriptor_;
	ParamTable params_;
	std::vector<std::string> problems_;
	std::vector<const Kernel*> kernels_;
	std::vector<const Analysis*> analyses_;
	std::vector<const StateEntryBase*> entries_;
	const LinearLight* linearLight_{nullptr};
};

/*! Reads a project from an older schema: each value is what `upgrade` makes of the old ones at that time. */
class UpgradedReader final : public Reader {
public:
	/*! `context` reads the old values, and outlives this. */
	UpgradedReader(const EffectModel& model, int fromSchema, const Context& context) : model_(model), schema_(fromSchema), context_(context) {}
	Stored read(const ParamSpec& spec, std::optional<Time> at) const override;
	std::vector<Time> keyTimes(const ParamSpec& spec) const override { return context_.reader->keyTimes(spec); }
	std::optional<Bytes> saved(const std::string& key) const override { return context_.reader->saved(key); }
	std::shared_ptr<const RecordMap> records(const std::string& key) const override { return context_.reader->records(key); }

private:
	const EffectModel& model_;
	int schema_;
	const Context& context_;
	mutable std::mutex mutex_;
	mutable std::vector<std::pair<std::optional<Time>, Upgrade::Written>> made_;
};

/*! Writes the values of an older project in their new form: once, or at each keyframe of the old values. */
Error writeUpgrade(const EffectModel& model, int fromSchema, const Context& context, Access& access);

}  // namespace detail
}  // namespace v0
}  // namespace opengrip
