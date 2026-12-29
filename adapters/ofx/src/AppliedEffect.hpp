// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  AppliedEffect.hpp
	@brief An applied effect: the host's actions as hooks of the one effect object.
*/
#pragma once

#include "Plugin.hpp"

#include <ofxgrip/ofx/effect/ParamSet.hpp>

#include <atomic>
#include <mutex>
#include <set>

namespace opengrip {
inline namespace v0 {
namespace ofx {

/*! The saved data of an applied effect at one moment. */
struct Saved {
	EffectId id;
	/*! By the keys of `stateKey`. */
	std::map<std::string, Bytes> entries;
	/*! By the analysis's key. */
	std::map<std::string, std::shared_ptr<const detail::RecordMap>> records;
	/*! The schema of the values, when the host took no new ones yet. */
	std::optional<int> olderSchema;
	/*! The parameters that the project does not know and the host took no value for yet. `valueInOldProjects` stands in. */
	std::set<ParameterId> unwritten;
	bool isOlder() const { return olderSchema || !unwritten.empty(); }
};

class ControlWindows;

class AppliedEffect final : public grip::ImageEffect {
public:
	explicit AppliedEffect(const Plugin& plugin);
	~AppliedEffect() override;

	const Plugin& plugin() const { return plugin_; }
	const detail::EffectModel& model() const { return plugin_.model(); }
	const Host& hostFacts() const { return *hostFacts_; }
	std::shared_ptr<const Saved> saved() const;
	/*! Null until the instance exists. */
	const grip::ParamSet& values() const { return params(); }
	std::string clipOf(ParameterId from) const { return plugin_.clipOf(from, context()); }
	/*! The clip that shows for an image, or nothing without a connected one. */
	std::optional<std::string> connectedClip(ParameterId from) const;
	std::optional<grip::RectD> regionOf(ParameterId from, double hostTime) const;
	/*! The stage outside a render. */
	Stage stageAt(double hostTime) const;

	// What an `Access` changes, on the main thread.
	Error save(const std::string& key, const Bytes& data);
	Error saveRecords(const std::string& analysis, const detail::RecordMap& records, Rate rate);
	void setLook(const detail::ParamSpec& spec, std::optional<bool> shown, std::optional<bool> enabled);

	/*! The user changed these parameters, or saved data, with a control of the effect. A host does not report the
	    plug-in's own writes, so the hooks run here. */
	void controlWrote(const std::vector<ParameterId>& written, double hostTime);

	/*! Runs a posted change now. */
	void run(const detail::PostedChange& change);
	bool writesAnyTime() const { return hostFacts_->has(Capability::WritesAnyTime); }

	void describe(grip::EffectDescriptor& effect) override { plugin_.describe(effect); }
	void describeInContext(grip::ContextDescriptor& context) override { plugin_.describeInContext(context); }
	grip::Error created() override;
	void destroyed() noexcept override;
	grip::Error changed(const grip::InstanceChangedArgs& change) override;
	void buildSnapshot(grip::RenderSnapshotBuilder& builder) override;
	std::optional<grip::RectD> regionOfDefinition(const grip::RegionArgs& args, const grip::RenderSnapshot& snapshot) override;
	std::optional<grip::ClipRegions> regionsOfInterest(const grip::RegionArgs& args, const grip::RenderSnapshot& snapshot) override;
	std::optional<grip::ClipFrames> framesNeeded(grip::Time time, const grip::RenderSnapshot& snapshot) override;
	std::optional<grip::Identical> identity(const grip::IsIdentityArgs& args, const grip::RenderSnapshot& snapshot) override;
	grip::Error render(grip::RenderFrame& frame) override;
	std::string interpolateCustom(const grip::ParamDeclaration& param, const std::string& left, const std::string& right, double amount, grip::Time time) override;
	std::unique_ptr<grip::OverlayControl> createOverlay(grip::OverlayParameters& parameters) override;

private:
	struct Look {
		bool shown{true};
		bool enabled{true};
	};
	/*! Reads the saved data, and says what an older release left out of it. */
	void restore();
	/*! Writes what a project from an older release lacks. What the host does not take stays for the next change. */
	void update(double hostTime);
	void storeSchema();
	/*! A duplicate takes an identifier of its own. */
	void separate();
	/*! Runs `changed` for a parameter, and shows what it has to tell. */
	Error runChanged(const detail::ParamSpec& spec, double hostTime);
	/*! Runs `refresh`, and shows the new values in the open windows. */
	void refresh(double hostTime);
	void setSaved(std::function<void(Saved&)> change);
	void show(const Error& error, const std::vector<std::string>& messages);

	const Plugin& plugin_;
	std::unique_ptr<const Host> hostFacts_;
	mutable std::mutex mutex_;
	/*! What the effect's own input covered at the last render. */
	std::optional<grip::RectD> renderedRegion_;
	std::shared_ptr<const Saved> saved_{std::make_shared<Saved>()};
	std::map<ParameterId, Look> looks_;
	std::atomic<bool> showsError_{false};
	std::shared_ptr<ControlWindows> windows_;
	bool live_{false};
};

/*! Makes `postChange` reach the applied effects of this bundle. */
void installPoster();

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
