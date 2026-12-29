// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "AppliedEffect.hpp"

#include "ControlWindows.hpp"
#include "Device.hpp"
#include "LiveEffects.hpp"
#include "OverlayParts.hpp"
#include "Values.hpp"

#include <ofxgrip/core/Plist.hpp>
#include <ofxgrip/core/Uuid.hpp>
#include <ofxgrip/ofx/api/ResolveExtensions.hpp>
#include <ofxgrip/ofx/effect/ClipInstance.hpp>
#include <ofxgrip/ofx/host/HostProfile.hpp>

#include <algorithm>
#include <cmath>

namespace opengrip {
inline namespace v0 {
namespace ofx {

using detail::ParamSpec;

namespace {

constexpr const char* kIdKey = "opengrip.id";
/*! The schema of the saved values, and the numbers of the parameters they belong to. */
constexpr const char* kSchemaKey = "opengrip.schema";

std::unique_ptr<const Host> factsOf(grip::HostInstance& instance, grip::EffectKind context)
{
	const grip::HostProfile& profile = instance.profile();
	detail::HostFacts facts{profile.hostLabel.empty() ? profile.hostName : profile.hostLabel, profile.hostVersion.toString(), {}, nullptr};
	const auto add = [&](Capability capability, bool on) {
		if (on) {
			facts.capabilities.insert(capability);
		}
	};
	add(Capability::HostTransition, context == grip::EffectKind::Transition);
	add(Capability::Keyframes, true);
	// Resolve's Edit and Color pages neither draw nor save a write from outside an action (Q-RESOLVE-047).
	add(Capability::WritesAnyTime, !profile.has(grip::Quirk::OutsideWritesNotSaved) || instance.resolvePage() == grip::resolve::kPageFusion);
	add(Capability::AnalysisFrames, true);
	add(Capability::DisabledState, true);
	add(Capability::ChangedEntries, !profile.has(grip::Quirk::NoDynamicChoices));
	add(Capability::PlayheadMoves, profile.suites.timeLine);
	add(Capability::Overlays, profile.capabilities.supportsOverlays);
	return std::make_unique<const Host>(std::move(facts));
}

}  // namespace

AppliedEffect::AppliedEffect(const Plugin& plugin) : plugin_(plugin), windows_(std::make_shared<ControlWindows>(*this)) {}

AppliedEffect::~AppliedEffect()
{
	windows_->closeAll();
	if (live_) {
		LiveEffects::shared().remove(*this, saved()->id);
	}
}

std::shared_ptr<const Saved> AppliedEffect::saved() const
{
	const std::lock_guard lock(mutex_);
	return saved_;
}

void AppliedEffect::setSaved(std::function<void(Saved&)> change)
{
	const std::lock_guard lock(mutex_);
	auto next = std::make_shared<Saved>(*saved_);
	change(*next);
	saved_ = std::move(next);
}

std::optional<std::string> AppliedEffect::connectedClip(ParameterId from) const
{
	if (from == 0 && !plugin_.hasOwnInput()) {
		return std::nullopt;
	}
	const std::string name = clipOf(from);
	const grip::ClipInstance own = clip(name);
	if (own.exists() && own.connected()) {
		return name;
	}
	const ParamSpec* spec = model().params().find(from);
	return spec != nullptr && spec->fallsBackToInput ? connectedClip(0) : std::nullopt;
}

std::optional<grip::RectD> AppliedEffect::regionOf(ParameterId from, double hostTime) const
{
	const std::optional<std::string> name = connectedClip(from);
	return name ? clip(*name).regionOfDefinition(hostTime) : std::nullopt;
}

Stage AppliedEffect::stageAt(double hostTime) const
{
	const std::optional<grip::RectD> rendered = [&] {
		const std::lock_guard lock(mutex_);
		return renderedRegion_;
	}();
	// The Fusion page waits for a render to answer. None runs while a script changes a locked composition, so the question
	// would never return. OpenFX allows the question in an action, and a window's events come outside one.
	const bool outside = grip::HostInstance::threadPhase() == grip::Phase::None;
	const std::optional<grip::RectD> region = host().resolvePage() == grip::resolve::kPageFusion || (outside && rendered) ? rendered : regionOf(0, hostTime);
	const std::string own = clipOf(0);
	const grip::RenderInfo info = host().renderInfo({.time = hostTime}, context(), plugin_.hasOwnInput() ? std::vector{own} : std::vector<std::string>{});
	return Stage::of(info, plugin_.hasOwnInput() ? info.clip(own) : nullptr, host().time().timeBounds(), region);
}

// ---- saved data ---------------------------------------------------------------------------------------

Error AppliedEffect::save(const std::string& key, const Bytes& data)
{
	if (Error error = host().state().store(key, data)) {
		return error;
	}
	setSaved([&](Saved& saved) { saved.entries[key] = data; });
	return Error::none();
}

Error AppliedEffect::saveRecords(const std::string& analysis, const detail::RecordMap& records, Rate rate)
{
	if (Error error = host().state().store(detail::recordsKey(analysis), detail::encodeRecords(records, rate))) {
		return error;
	}
	setSaved([&](Saved& saved) { saved.records[analysis] = std::make_shared<const detail::RecordMap>(records); });
	return Error::none();
}

void AppliedEffect::storeSchema()
{
	Bytes bytes;
	ByteWriter out(bytes);
	out.i32(model().descriptor().schema);
	for (const ParamSpec& spec : model().params().specs()) {
		out.u32(spec.id);
	}
	static_cast<void>(host().state().store(kSchemaKey, bytes));
}

void AppliedEffect::restore()
{
	grip::PersistenceService& state = host().state();
	const auto load = [&](const std::string& key) {
		Bytes bytes;
		return state.load(key, bytes).ok() ? std::optional<Bytes>(std::move(bytes)) : std::nullopt;
	};
	// The host is asked first, because `setSaved` holds a lock.
	Saved found;
	if (const std::optional<Bytes> id = load(kIdKey)) {
		found.id.assign(id->begin(), id->end());
	}
	for (const detail::StateEntryBase* entry : model().entries()) {
		if (std::optional<Bytes> data = load(detail::stateKey(entry->key()))) {
			found.entries[detail::stateKey(entry->key())] = *std::move(data);
		}
	}
	for (const Analysis* analysis : model().analyses()) {
		if (const std::optional<Bytes> data = load(detail::recordsKey(analysis->key()))) {
			found.records[analysis->key()] = detail::decodeRecords(*data);
		}
	}
	setSaved([&](Saved& saved) { saved = std::move(found); });
	if (saved()->id.empty()) {
		const EffectId id = grip::makeUuid();
		static_cast<void>(state.store(kIdKey, Bytes(id.begin(), id.end())));
		setSaved([&](Saved& saved) { saved.id = id; });
	}

	const std::optional<Bytes> stored = load(kSchemaKey);
	ByteReader in(stored ? std::span<const std::uint8_t>(*stored) : std::span<const std::uint8_t>());
	std::int32_t schema = 0;
	if (!in.i32(schema)) {
		// A new effect.
		storeSchema();
		return;
	}
	std::set<ParameterId> known;
	for (std::uint32_t id = 0; in.u32(id);) {
		known.insert(id);
	}
	bool changes = false;
	setSaved([&](Saved& saved) {
		for (const ParamSpec& spec : model().params().specs()) {
			if (known.contains(spec.id)) {
				continue;
			}
			changes = true;
			if (!std::holds_alternative<std::monostate>(spec.valueInOldProjects)) {
				saved.unwritten.insert(spec.id);
			}
		}
		if (schema < model().descriptor().schema) {
			saved.olderSchema = schema;
		}
	});
	if (changes && !saved()->isOlder()) {
		storeSchema();
	}
}

void AppliedEffect::update(double hostTime)
{
	const std::shared_ptr<const Saved> before = saved();
	if (!before->isOlder()) {
		return;
	}
	LiveAccess access(*this, hostTime);
	for (const ParameterId id : before->unwritten) {
		const ParamSpec& spec = *model().params().find(id);
		if (access.write(spec, placedDefault(spec.valueInOldProjects, access.stage())).ok()) {
			setSaved([&](Saved& saved) { saved.unwritten.erase(id); });
		}
	}
	if (before->olderSchema) {
		if (const Error error = detail::writeUpgrade(model(), *before->olderSchema, access.context(), access)) {
			// Until then, each read runs `upgrade`.
			host().log().warning("The older values are not written yet: " + error.message() + " " + error.detail());
			return;
		}
		setSaved([](Saved& saved) { saved.olderSchema.reset(); });
	}
	if (!saved()->isOlder()) {
		storeSchema();
	}
}

void AppliedEffect::separate()
{
	const EffectId former = saved()->id;
	if (LiveEffects::shared().count(former) < 2) {
		return;
	}
	const EffectId id = grip::makeUuid();
	if (host().state().store(kIdKey, Bytes(id.begin(), id.end()))) {
		return;
	}
	setSaved([&](Saved& saved) { saved.id = id; });
	LiveEffects::shared().rename(*this, former, id);
}

// ---- the parameters outside a render ------------------------------------------------------------------

grip::Error AppliedEffect::created()
{
	hostFacts_ = factsOf(host(), context());
	const double now = host().time().currentTime();
	restore();
	// Resolve's Color page drops a text that is written now (Q-RESOLVE-042), so the user's first change brings the values.
	if (!host().profile().has(grip::Quirk::ColorPageLosesStateWrites) || host().resolvePage() != grip::resolve::kPageColor) {
		update(now);
	}
	LiveEffects::shared().add(*this, saved()->id);
	live_ = true;
	refresh(now);
	return grip::Error::none();
}

void AppliedEffect::destroyed() noexcept
{
	windows_->closeAll();
	if (std::exchange(live_, false)) {
		const EffectId id = saved()->id;
		if (LiveEffects::shared().remove(*this, id)) {
			model().ended(id);
		}
	}
}

void AppliedEffect::setLook(const ParamSpec& spec, std::optional<bool> shown, std::optional<bool> enabled)
{
	Look look;
	{
		// A posted change can come from another thread.
		const std::lock_guard lock(mutex_);
		Look& known = looks_.try_emplace(spec.id, Look{!spec.hidden, true}).first->second;
		known = {shown.value_or(known.shown), enabled.value_or(known.enabled)};
		look = known;
	}
	if (opensWindow(spec) && !(look.shown && look.enabled)) {
		windows_->close(spec.id);
	}
	const grip::ParamHandle handle = params().handle(shownName(spec));
	// An image is a clip.
	if (!handle) {
		return;
	}
	if (host().profile().has(grip::Quirk::SecretIsPermanent)) {
		static_cast<void>(params().setEnabled(handle, look.enabled && look.shown));
		return;
	}
	if (shown) {
		static_cast<void>(params().setSecret(handle, !look.shown));
	}
	if (enabled) {
		static_cast<void>(params().setEnabled(handle, look.enabled));
	}
}

void AppliedEffect::refresh(double hostTime)
{
	{
		LiveAccess access(*this, hostTime);
		model().refresh(access.context(), access);
	}
	windows_->follow();
}

void AppliedEffect::show(const Error& error, const std::vector<std::string>& messages)
{
	for (const std::string& text : messages) {
		static_cast<void>(host().feedback().message(grip::MessageKind::Message, "opengrip.message", text));
	}
	if (error && error.code() != ErrorCode::Cancelled) {
		static_cast<void>(host().feedback().message(grip::MessageKind::Error, "opengrip.error", error.message()));
	}
}

Error AppliedEffect::runChanged(const ParamSpec& spec, double hostTime)
{
	Error error = Error::none();
	std::vector<std::string> messages;
	{
		LiveAccess access(*this, hostTime);
		const detail::Context context = access.context();
		error = model().changed(context, access, spec.id);
		messages = access.messages();
	}
	show(error, messages);
	return error;
}

void AppliedEffect::controlWrote(const std::vector<ParameterId>& written, double hostTime)
{
	separate();
	for (const ParameterId id : written) {
		if (saved()->unwritten.contains(id)) {
			setSaved([&](Saved& saved) { saved.unwritten.erase(id); });
		}
		static_cast<void>(runChanged(*model().params().find(id), hostTime));
	}
	refresh(hostTime);
	static_cast<void>(flush());
}

void AppliedEffect::run(const detail::PostedChange& change)
{
	const double now = host().time().currentTime();
	{
		LiveAccess access(*this, now);
		const detail::Context context = access.context();
		const Error error = detail::guarded([&] {
			Writer writer(context, access);
			return change(writer);
		});
		if (error) {
			host().log().error("A posted change failed: " + error.message() + " " + error.detail());
		}
	}
	refresh(now);
	static_cast<void>(flush());
}

grip::Error AppliedEffect::changed(const grip::InstanceChangedArgs& change)
{
	if (change.reason == grip::ChangeReason::TimeChanged) {
		windows_->follow();
		return grip::Error::none();
	}
	Error error = Error::none();
	if (change.reason == grip::ChangeReason::UserEdited) {
		separate();
		if (saved()->isOlder()) {
			if (const ParamSpec* spec = model().params().find(std::string_view(change.name))) {
				setSaved([&](Saved& saved) { saved.unwritten.erase(spec->id); });
			}
			update(change.time);
		}
		for (const detail::PostedChange& posted : LiveEffects::shared().takeWaiting(saved()->id)) {
			run(posted);
		}
		if (const ParamSpec* button = windowOf(model().params(), change.name)) {
			error = windows_->open(*button);
			show(error, {});
		} else if (const ParamSpec* spec = model().params().find(std::string_view(change.name))) {
			error = runChanged(*spec, change.time);
		}
	}
	refresh(change.time);
	return toHost(error);
}

std::string AppliedEffect::interpolateCustom(const grip::ParamDeclaration& param, const std::string& left, const std::string& right, double amount, grip::Time time)
{
	const ParamSpec* spec = model().params().find(param.id);
	if (spec == nullptr || !hasEditor(*spec) || !spec->between) {
		return ImageEffect::interpolateCustom(param, left, right, amount, time);
	}
	Bytes a;
	Bytes b;
	if (!grip::base64Decode(left, a) || !grip::base64Decode(right, b)) {
		return left;
	}
	return grip::base64Encode(spec->between(a, b, amount));
}

std::unique_ptr<grip::OverlayControl> AppliedEffect::createOverlay(grip::OverlayParameters& parameters)
{
	return makeOverlay(*this, parameters);
}

// ---- the questions of a render ------------------------------------------------------------------------

namespace {

Point scaleOf(const grip::Point2D& renderScale, const grip::RenderSnapshot& snapshot)
{
	const double aspect = snapshot.info().pixelAspect > 0 ? snapshot.info().pixelAspect : 1;
	return {renderScale.x / aspect, renderScale.y};
}

/*! A window of pixels as a part of the host's plane. Nothing for no window. */
std::optional<grip::RectD> regionOfWindow(const grip::RectI& window, Point scale)
{
	if (window.empty() || !(scale.x > 0) || !(scale.y > 0)) {
		return std::nullopt;
	}
	return grip::RectD{window.x1 / scale.x, window.y1 / scale.y, window.x2 / scale.x, window.y2 / scale.y};
}

}  // namespace

std::optional<grip::RectD> AppliedEffect::regionOfDefinition(const grip::RegionArgs& args, const grip::RenderSnapshot& snapshot)
{
	Query query(*this, snapshot, std::nullopt, scaleOf(args.renderScale, snapshot));
	if (query.error() || query.plan().output.empty()) {
		return std::nullopt;
	}
	return query.stage().out(query.plan().output);
}

std::optional<grip::ClipRegions> AppliedEffect::regionsOfInterest(const grip::RegionArgs& args, const grip::RenderSnapshot& snapshot)
{
	Query query(*this, snapshot, args.regionOfInterest, scaleOf(args.renderScale, snapshot));
	if (query.error()) {
		return std::nullopt;
	}
	std::map<std::string, Rect> areas;
	for (const auto& [input, planned] : query.plan().inputs) {
		if (const std::optional<std::string> clip = connectedClip(planned.from)) {
			areas[*clip] = areas[*clip].unite(planned.area);
		}
	}
	grip::ClipRegions regions;
	for (const auto& [clip, area] : areas) {
		if (!area.empty()) {
			regions[clip] = query.stage().out(area);
		}
	}
	return regions;
}

std::optional<grip::ClipFrames> AppliedEffect::framesNeeded(grip::Time, const grip::RenderSnapshot& snapshot)
{
	if (!model().descriptor().readsOtherTimes) {
		return std::nullopt;
	}
	Query query(*this, snapshot, std::nullopt, scaleOf(snapshot.info().renderScale, snapshot));
	if (query.error()) {
		return std::nullopt;
	}
	grip::ClipFrames frames;
	for (const auto& [input, planned] : query.plan().inputs) {
		if (const std::optional<std::string> clip = connectedClip(planned.from)) {
			const double time = query.stage().hostTime(planned.time);
			std::vector<grip::FrameRange>& ranges = frames[*clip];
			if (std::none_of(ranges.begin(), ranges.end(), [&](const grip::FrameRange& range) { return range.first == time; })) {
				ranges.push_back({time, time});
			}
		}
	}
	return frames;
}

std::optional<grip::Identical> AppliedEffect::identity(const grip::IsIdentityArgs& args, const grip::RenderSnapshot& snapshot)
{
	const Point scale = scaleOf(args.renderScale, snapshot);
	Query query(*this, snapshot, regionOfWindow(args.renderWindow, scale), scale);
	const std::optional<Input> same = query.plan().passThrough;
	if (query.error() || !same) {
		return std::nullopt;
	}
	const auto planned = query.plan().inputs.find(*same);
	const std::optional<std::string> clip = planned != query.plan().inputs.end() ? connectedClip(planned->second.from) : std::nullopt;
	// Without an image, `render` gives a transparent one.
	return clip ? std::optional<grip::Identical>({*clip, query.stage().hostTime(planned->second.time)}) : std::nullopt;
}

grip::Error AppliedEffect::render(grip::RenderFrame& frame)
{
	const grip::ImageDesc& output = frame.outputIsGpu() ? frame.outputGpu.desc : frame.output.desc;
	const double aspect = output.pixelAspect > 0 ? output.pixelAspect : 1;
	const Point scale{frame.args.renderScale.x / aspect, frame.args.renderScale.y};
	Query query(*this, frame.snapshot, regionOfWindow(frame.args.renderWindow, scale), scale);
	Error error = query.error();
	if (error.ok()) {
		const FrameDevice device(*this, frame, query.stage(), query.plan());
		error = model().render(query.context(), query.plan(), device);
		if (error.ok()) {
			error = device.finish();
		}
	}
	if (error && error.code() != ErrorCode::Cancelled) {
		static_cast<void>(host().feedback().setPersistentMessage(grip::MessageKind::Error, "opengrip.render", error.message()));
		showsError_ = true;
	} else if (error.ok() && showsError_.exchange(false)) {
		static_cast<void>(host().feedback().clearPersistentMessage());
	}
	return toHost(error);
}

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
