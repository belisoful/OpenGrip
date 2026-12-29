// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "Values.hpp"

#include "Device.hpp"

#include <ofxgrip/core/ColorPicker.hpp>
#include <ofxgrip/ofx/effect/ClipInstance.hpp>

#include <algorithm>
#include <cmath>

namespace opengrip {
inline namespace v0 {
namespace ofx {

using detail::ParamSpec;
using detail::Stored;

namespace {

constexpr const char* kStageKey = "opengrip.stage";

std::optional<Bytes> entryOf(const Saved& saved, const std::string& key)
{
	const auto found = saved.entries.find(detail::stateKey(key));
	return found != saved.entries.end() ? std::optional<Bytes>(found->second) : std::nullopt;
}

std::shared_ptr<const detail::RecordMap> recordsOf(const Saved& saved, const std::string& key)
{
	const auto found = saved.records.find(key);
	return found != saved.records.end() ? found->second : nullptr;
}

Stored readAt(const AppliedEffect& effect, const Stage& stage, const ParamSpec& spec, double hostTime)
{
	if (effect.saved()->unwritten.contains(spec.id)) {
		return placedDefault(spec.valueInOldProjects, stage);
	}
	grip::Value value;
	return effect.values().read(spec.id, hostTime, value) ? Stored() : toStored(spec, value, stage);
}

std::vector<Time> keyTimesOf(const AppliedEffect& effect, const Stage& stage, const ParamSpec& spec)
{
	std::vector<grip::Time> host;
	std::vector<Time> times;
	if (effect.values().exists(effect.values().handle(spec.key)) && effect.values().keyTimes(effect.values().handle(spec.key), host).ok()) {
		for (const grip::Time time : host) {
			times.push_back(stage.timeOf(time));
		}
	}
	return times;
}

detail::Moment momentAt(const AppliedEffect& effect, const Stage& stage, double hostTime, const EffectId& id)
{
	detail::Moment moment;
	moment.time = stage.timeOf(hostTime);
	moment.frameIndex = moment.time.frameIndex(stage.rate);
	moment.clip = stage.clip;
	moment.size = stage.size;
	moment.requested = {0, 0, stage.size.width, stage.size.height};
	moment.effectId = id;
	moment.host = &effect.hostFacts();
	return moment;
}

}  // namespace

// ---- one action ---------------------------------------------------------------------------------------

Stored SnapshotReader::read(const ParamSpec& spec, std::optional<Time> at) const
{
	if (saved_->unwritten.contains(spec.id)) {
		return placedDefault(spec.valueInOldProjects, stage_);
	}
	if (at) {
		return readAt(effect_, stage_, spec, stage_.hostTime(*at));
	}
	const grip::Value* value = snapshot_.value(spec.id);
	return value != nullptr ? toStored(spec, *value, stage_) : Stored();
}

std::vector<Time> SnapshotReader::keyTimes(const ParamSpec& spec) const
{
	return keyTimesOf(effect_, stage_, spec);
}

std::optional<Bytes> SnapshotReader::saved(const std::string& key) const
{
	return entryOf(*saved_, key);
}

std::shared_ptr<const detail::RecordMap> SnapshotReader::records(const std::string& key) const
{
	return recordsOf(*saved_, key);
}

void AppliedEffect::buildSnapshot(grip::RenderSnapshotBuilder& builder)
{
	const std::optional<grip::RectD> region = regionOf(0, builder.info().time);
	{
		const std::lock_guard lock(mutex_);
		renderedRegion_ = region;
	}
	const grip::RenderInfo& info = builder.info();
	const Stage stage = Stage::of(info, plugin_.hasOwnInput() ? info.clip(clipOf(0)) : nullptr, host().time().timeBounds(), region);
	builder.setExtra(kStageKey, stage.encode());
	if (const LinearLight* linear = model().linearLight()) {
		grip::RenderInfo named = info;
		// The rows of the menu: automatic, sRGB, Rec. 709, linear.
		constexpr std::array<const char*, 4> kSpaces{"", "srgb_display", "rec1886_rec709_display", "lin_rec709_srgb"};
		const int row = builder.snapshot().integer(linear->menu());
		if (row > 0 && row < static_cast<int>(kSpaces.size())) {
			named.colourspace = kSpaces[static_cast<std::size_t>(row)];
		} else if (!grip::colorSpaceNamed(named.colourspace)) {
			// A host that names no space shows Rec. 709.
			named.colourspace = kSpaces[2];
		}
		builder.setInfo(std::move(named));
	}
}

Query::Query(const AppliedEffect& effect, const grip::RenderSnapshot& snapshot, const std::optional<grip::RectD>& window, Point scale)
: stage_([&] {
	const Bytes* bytes = snapshot.extra(kStageKey);
	return bytes != nullptr ? Stage::decode(*bytes).value_or(Stage{}) : Stage{};
}()), reader_(effect, snapshot, stage_)
{
	const grip::RenderInfo& info = snapshot.info();
	if (!std::isfinite(info.time)) {
		error_ = Error::make(ErrorCode::InvalidValue, "The effect cannot render.", "The host asked for a frame without a valid time.");
		return;
	}
	context_.params = &effect.model().params();
	context_.reader = &reader_;
	context_.moment = momentAt(effect, stage_, info.time, reader_.all().id);
	context_.moment.scale = scale;
	context_.moment.draft = info.draft;
	if (window) {
		context_.moment.requested = stage_.in(*window);
	}
	if (effect.model().descriptor().kind == EffectKind::Transition) {
		const double slider = snapshot.number(kProgressId);
		context_.moment.progress = std::clamp(info.transition.value_or(slider), 0.0, 1.0);
	}
	if (const std::optional<int> schema = reader_.all().olderSchema) {
		older_ = context_;
		upgraded_ = std::make_unique<detail::UpgradedReader>(effect.model(), *schema, older_);
		context_.reader = upgraded_.get();
	}

	class Areas final : public detail::AreaSource {
	public:
		Areas(const AppliedEffect& effect, const Stage& stage) : effect_(effect), stage_(stage) {}
		std::optional<Rect> area(ParameterId from, Time time) const override
		{
			const std::optional<grip::RectD> region = effect_.regionOf(from, stage_.hostTime(time));
			return region ? std::optional<Rect>(stage_.in(*region)) : std::nullopt;
		}

	private:
		const AppliedEffect& effect_;
		const Stage& stage_;
	};
	error_ = effect.model().prepare(context_, Areas(effect, stage_), plan_);
}

// ---- outside a render ---------------------------------------------------------------------------------

void LiveAccess::moveTo(double hostTime)
{
	stage_ = effect_.stageAt(hostTime);
	time_ = hostTime;
}

detail::Context LiveAccess::context() const
{
	detail::Context context;
	context.params = &effect_.model().params();
	context.reader = this;
	context.moment = momentAt(effect_, stage_, time_, effect_.saved()->id);
	return context;
}

Stored LiveAccess::read(const ParamSpec& spec, std::optional<Time> at) const
{
	return hasValue(spec) ? readAt(effect_, stage_, spec, at ? stage_.hostTime(*at) : time_) : Stored();
}

std::vector<Time> LiveAccess::keyTimes(const ParamSpec& spec) const
{
	return keyTimesOf(effect_, stage_, spec);
}

std::optional<Bytes> LiveAccess::saved(const std::string& key) const
{
	return entryOf(*effect_.saved(), key);
}

std::shared_ptr<const detail::RecordMap> LiveAccess::records(const std::string& key) const
{
	return recordsOf(*effect_.saved(), key);
}

void LiveAccess::beginEdit()
{
	if (!edit_) {
		edit_.emplace(effect_.params(), effect_.model().descriptor().name);
	}
}

void ControlSession::moveTo(double hostTime)
{
	time_ = hostTime;
	access_.moveTo(hostTime);
	context_.moment = access_.context().moment;
}

bool ControlSession::endEvent(bool closesStep)
{
	const std::optional<std::vector<ParameterId>> written = access_.takeWritten();
	if (written) {
		// The step is still open, so what the hooks write belongs to it.
		effect_.controlWrote(*written, time_);
	}
	if (closesStep) {
		access_.endEdit();
	}
	return written.has_value();
}

Error LiveAccess::write(const ParamSpec& spec, const Stored& value)
{
	beginEdit();
	grip::ParamSet& params = effect_.params();
	const grip::ParamHandle handle = params.handle(spec.key);
	unsigned keys = 0;
	// As the host's own controls do, a write adds a keyframe only to a parameter that has some.
	const bool animated = spec.animates && params.keyCount(handle, keys).ok() && keys > 0;
	if (Error error = params.write(spec.id, animated ? std::optional<grip::Time>(time_) : std::nullopt, fromStored(spec, value, stage_))) {
		return error;
	}
	std::vector<ParameterId>& written = written_ ? *written_ : written_.emplace();
	if (std::find(written.begin(), written.end(), spec.id) == written.end()) {
		written.push_back(spec.id);
	}
	return Error::none();
}

Error LiveAccess::writeKeys(const ParamSpec& spec, const std::vector<std::pair<Time, Stored>>& keys)
{
	beginEdit();
	grip::ParamSet& params = effect_.params();
	const grip::ParamHandle handle = params.handle(spec.key);
	if (keys.empty()) {
		// The host leaves it open which value stays, so the current one is written.
		const Stored now = read(spec, std::nullopt);
		if (Error error = params.deleteAllKeys(handle)) {
			return error;
		}
		return params.write(spec.id, std::nullopt, fromStored(spec, now, stage_));
	}
	std::vector<std::pair<grip::Time, grip::Value>> values;
	for (const auto& [time, value] : keys) {
		values.emplace_back(stage_.hostTime(time), fromStored(spec, value, stage_));
	}
	return params.writeKeys(handle, values);
}

Error LiveAccess::save(const std::string& key, const Bytes& data)
{
	beginEdit();
	if (!written_) {
		written_.emplace();
	}
	return effect_.save(detail::stateKey(key), data);
}

void LiveAccess::rename(const ParamSpec& spec, const std::string& name)
{
	if (const grip::ParamHandle handle = effect_.params().handle(shownName(spec))) {
		static_cast<void>(effect_.params().setLabel(handle, name));
	}
}

void LiveAccess::entries(const ParamSpec& spec, const std::vector<std::string>& names)
{
	const grip::ParamHandle handle = effect_.params().handle(spec.key);
	if (!handle || !effect_.hostFacts().has(Capability::ChangedEntries)) {
		return;
	}
	std::vector<grip::ChoiceEntry> options;
	for (const std::string& name : names) {
		options.push_back({name, {}, std::nullopt});
	}
	static_cast<void>(effect_.params().setOptions(handle, options));
}

std::optional<RGB> LiveAccess::pickColor(const std::string& title, RGB start)
{
	const auto picked = grip::pickColor(title, start);
	return picked.ok() && picked.value() ? std::optional<RGB>(*picked.value()) : std::nullopt;
}

Error LiveAccess::movePlayhead(Time time)
{
	return effect_.host().time().movePlayhead(stage_.hostTime(time));
}

Error LiveAccess::analyze(const Analysis& analysis, const AnalysisRange& range)
{
	const std::optional<std::string> name = effect_.connectedClip(0);
	if (!name || !stage_.clip) {
		return Error::make(ErrorCode::Unsupported, "There are no frames to analyze.", "The input is not connected, or its length is not known.");
	}
	const std::vector<std::int64_t> frames = detail::framesOf(range, *stage_.clip);
	if (frames.empty()) {
		return Error::make(ErrorCode::InvalidValue, "There are no frames to analyze.", "The range lies outside the clip.");
	}
	const detail::Context context = this->context();
	std::unique_ptr<AnalysisPass> pass;
	if (Error error = detail::guarded([&] { return pass = analysis.maker()(Values(context)), Error::none(); })) {
		return error;
	}
	if (pass == nullptr) {
		return Error::make(ErrorCode::Failed, "The effect failed.", "The analysis made no pass.");
	}

	const grip::ClipInstance clip = effect_.clip(*name);
	const PixelForm form = PixelForm::of(effect_, effect_.snapshotAt({.time = time_}));
	grip::FeedbackService& feedback = effect_.host().feedback();
	static_cast<void>(feedback.progressStart("Analyzing"));
	const struct End {
		grip::FeedbackService& feedback;
		~End() { static_cast<void>(feedback.progressEnd()); }
	} end{feedback};
	const Error cancelled = Error::make(ErrorCode::Cancelled, "The analysis was cancelled.");
	detail::RecordMap records;
	for (std::size_t i = 0; i < frames.size(); ++i) {
		if (feedback.abortRequested()) {
			return cancelled;
		}
		const Time time = Time::ofFrame(frames[i], stage_.rate);
		grip::HostFrame fetched;
		if (Error error = clip.image(stage_.hostTime(time), fetched)) {
			return error;
		}
		const Image image = imageOf(fetched.view, stage_, form, std::nullopt, fetched.owner);
		Bytes record;
		if (Error error = detail::guarded([&] { return pass->frame({image, time, frames[i]}, record); })) {
			return error;
		}
		if (!record.empty()) {
			records[frames[i]] = std::move(record);
		}
		if (feedback.progressUpdate(static_cast<double>(i + 1) / static_cast<double>(frames.size())).isCancellation()) {
			return cancelled;
		}
	}
	beginEdit();
	if (Error error = effect_.saveRecords(analysis.key(), records, stage_.rate)) {
		return error;
	}
	return detail::EffectModel::ended(*pass, context, *this);
}

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
