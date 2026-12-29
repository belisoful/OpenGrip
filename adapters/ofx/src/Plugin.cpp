// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "Plugin.hpp"

#include "AppliedEffect.hpp"

#include <ofxgrip/core/ColorGamut.hpp>
#include <ofxgrip/ofx/components/Unpremultiply.hpp>
#include <ofxgrip/ofx/effect/KernelBackends.hpp>
#include <ofxgrip/ofx/effect/PluginRegistry.hpp>
#include <ofxgrip/ofx/effect/Registration.hpp>
#include <ofxgrip/ofx/effect/RenderStage.hpp>
#include <ofxgrip/ofx/ext/Resolve.hpp>

#include <algorithm>

namespace opengrip {
inline namespace v0 {
namespace ofx {

Plugin::Plugin(std::unique_ptr<Effect> effect, const std::string& product) : model_(std::move(effect))
{
	const EffectDescriptor& stated = model_.descriptor();
	identifier_ = stated.ids.openfx.empty() ? product + "." + stated.key : stated.ids.openfx;
	for (const Kernel* kernel : model_.kernels()) {
		programs_[kernel] = std::make_unique<const grip::KernelPrograms>(std::vector{grip::kernelRecordFor(kernel->embedded())});
	}
}

const grip::KernelPrograms* Plugin::programs(const Kernel& kernel) const
{
	const auto found = programs_.find(&kernel);
	return found != programs_.end() ? found->second.get() : nullptr;
}

void Plugin::describe(grip::EffectDescriptor& effect) const
{
	const EffectDescriptor& stated = model_.descriptor();
	effect.label = stated.name;
	effect.shortLabel = stated.shortName.empty() ? stated.name : stated.shortName;
	effect.grouping = stated.category;
	effect.description = stated.about;
	switch (stated.kind) {
	case EffectKind::Filter:
		effect.contexts = {grip::EffectKind::Filter, grip::EffectKind::General};
		break;
	case EffectKind::Generator:
		effect.contexts = {grip::EffectKind::Generator, grip::EffectKind::General};
		break;
	case EffectKind::Transition:
		effect.contexts = {grip::EffectKind::Transition, grip::EffectKind::Filter, grip::EffectKind::General};
		break;
	}
	effect.threadSafety = grip::ThreadSafety::FullySafe;
	// A host picks among these by the depth of its frames. Resolve's Fusion page has half floats, and gives an effect that
	// does not take them 8 bits.
	effect.depths = {grip::BitDepth::UInt8, grip::BitDepth::UInt16, grip::BitDepth::Half, grip::BitDepth::Float};
	effect.frameVarying = stated.variesOverTime;
	effect.temporalAccess = stated.readsOtherTimes;
	effect.overlay = stated.drawsOverlay;
	effect.colourManagement = model_.linearLight() != nullptr;
	if (stated.pixelLocal) {
		grip::resolve::declareNoSpatialAwareness(effect);
	}
	if (programs_.empty()) {
		// Pixels in memory. A host without a CPU path copies the frame itself.
		return;
	}
	grip::registerKernelBackends();
	const auto runsOn = [&](grip::GpuApi api) {
		return grip::renderStageRunsOn(api) && std::all_of(programs_.begin(), programs_.end(), [&](const auto& one) { return one.second->resolveOn(api) && one.second->loadOn(api, effect.log); }) && (!effect.colourManagement || grip::kernelsConvertColorOn(api, effect.log));
	};
	effect.cpuRender = std::all_of(programs_.begin(), programs_.end(), [](const auto& one) { return one.second->resolveOn(grip::GpuApi::None); });
	effect.metalRender = runsOn(grip::GpuApi::Metal);
	effect.cudaRender = runsOn(grip::GpuApi::Cuda);
	effect.cudaStream = effect.cudaRender;
	effect.openCLRender = runsOn(grip::GpuApi::OpenCL);
}

std::string Plugin::clipOf(ParameterId from, grip::EffectKind context) const
{
	const bool transition = context == grip::EffectKind::Transition;
	if (from == 0) {
		return transition ? grip::kClipSourceFrom : grip::kClipSource;
	}
	if (from == kNextImageId && transition) {
		return grip::kClipSourceTo;
	}
	const detail::ParamSpec* spec = model_.params().find(from);
	return spec != nullptr ? spec->key : std::string();
}

void Plugin::describeInContext(grip::ContextDescriptor& context) const
{
	const EffectDescriptor& stated = model_.descriptor();
	const bool transition = context.context() == grip::EffectKind::Transition;
	std::vector<std::string> clips;
	const auto complete = [&](grip::ClipBuilder clip) {
		clip.components({grip::Components::RGBA}).temporalAccess(stated.readsOtherTimes);
		clips.push_back(static_cast<grip::ClipHandle>(clip).name);
	};
	context.outputComponents({grip::Components::RGBA});
	if (hasOwnInput()) {
		// The General context has no clip of its own.
		complete(context.context() == grip::EffectKind::General ? context.addClip(grip::kClipSource) : context.clip(clipOf(0, context.context())));
	}
	if (transition) {
		complete(context.clip(grip::kClipSourceTo));
		static_cast<void>(context.contextParameter());
	}
	for (const detail::ParamSpec& spec : model_.params().specs()) {
		if (transition && detail::EffectModel::isOwn(spec)) {
			// The host supplies the second image and drives the progress.
			continue;
		}
		if (spec.kind == ParamKind::Image) {
			complete(context.addClip(spec.key).label(spec.name).optional());
		} else {
			declareParameter(context, spec, model_.params());
		}
	}
	if (stated.alpha == Alpha::Straight) {
		context.add<grip::Unpremultiply>(grip::UnpremultiplyOptions{.clips = clips, .parameter = false});
	}
}

const std::vector<std::unique_ptr<Plugin>>& plugins(const std::string& product)
{
	static const std::vector<std::unique_ptr<Plugin>> all = [&] {
		std::vector<std::unique_ptr<Plugin>> made;
		for (const detail::EffectMaker& make : detail::effectMakers()) {
			auto plugin = std::make_unique<Plugin>(make(), product);
			for (const std::string& problem : plugin->model().problems()) {
				detail::logOnce(problem);
			}
			// An effect with a wrong statement is not offered. The build's check names the mistake.
			if (plugin->model().problems().empty()) {
				made.push_back(std::move(plugin));
			}
		}
		return made;
	}();
	return all;
}

void registerPlugins(const std::string& product)
{
	for (const std::unique_ptr<Plugin>& plugin : plugins(product)) {
		const EffectDescriptor& stated = plugin->model().descriptor();
		const Version& version = stated.version;
		grip::EffectRegistration registration;
		registration.identifier = plugin->identifier();
		registration.major = stated.ids.openfxMajor;
		// A host offers the highest minor number. The order of the numbers follows the versions.
		registration.minor = version.major * 256 + version.minor * 16 + version.patch;
		// All effects of the product write to the log of the last one that the host loads.
		registration.onLoad = [](const grip::HostProfile&, grip::LogService& log) { detail::setLog([&log](const std::string& text) { log.warning(text); }); };
		grip::registerEffect(std::move(registration), [&plugin = *plugin] { return std::make_unique<AppliedEffect>(plugin); });
	}
	installPoster();
}

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
