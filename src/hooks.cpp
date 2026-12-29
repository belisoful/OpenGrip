// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include <opengrip/opengrip.hpp>

#include <ofxgrip/core/FrameData.hpp>

#include <algorithm>
#include <new>
#include <stdexcept>

namespace opengrip {
inline namespace v0 {

namespace detail {

const ParamSpec& Context::spec(ParameterId id) const
{
	const ParamSpec* spec = params->find(id);
	if (spec == nullptr) {
		throw std::logic_error("The effect uses a parameter that it did not declare: " + std::to_string(id));
	}
	return *spec;
}

Error guarded(const std::function<Error()>& hook)
{
	constexpr const char* kFailed = "The effect failed.";
	try {
		return hook();
	} catch (const std::bad_alloc&) {
		return Error::make(ErrorCode::Memory, "The effect ran out of memory.");
	} catch (const std::exception& failure) {
		return Error::make(ErrorCode::Failed, kFailed, failure.what());
	} catch (...) {
		return Error::make(ErrorCode::Failed, kFailed, "It threw something that is no exception.");
	}
}

std::vector<EffectMaker>& effectMakers()
{
	static std::vector<EffectMaker> makers;
	return makers;
}

namespace {

struct Poster {
	std::mutex mutex;
	std::function<Posted(const EffectId&, PostedChange)> post;
	static Poster& shared()
	{
		static Poster poster;
		return poster;
	}
};

}  // namespace

void setPoster(std::function<Posted(const EffectId&, PostedChange)> post)
{
	const std::lock_guard lock(Poster::shared().mutex);
	Poster::shared().post = std::move(post);
}

}  // namespace detail

Posted postChange(const EffectId& effect, std::function<Error(Writer&)> change)
{
	std::function<Posted(const EffectId&, detail::PostedChange)> post;
	{
		const std::lock_guard lock(detail::Poster::shared().mutex);
		post = detail::Poster::shared().post;
	}
	return post ? post(effect, std::move(change)) : Posted::Gone;
}

// ---- changes ------------------------------------------------------------------------------------------

Error Writer::writeKeys(const detail::ParamSpec& spec, std::vector<std::pair<Time, detail::Stored>> keys)
{
	if (!host().has(Capability::Keyframes) || !spec.animates) {
		if (keys.empty()) {
			return Error::none();
		}
		// The parameter gets the value of the last keyframe up to now.
		std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		const auto after = std::find_if(keys.begin(), keys.end(), [&](const auto& key) { return key.first > time(); });
		return access_->write(spec, after != keys.begin() ? std::prev(after)->second : after->second);
	}
	return access_->writeKeys(spec, keys);
}

Error Change::movePlayhead(Time time)
{
	return host().has(Capability::PlayheadMoves) ? access().movePlayhead(time) : Error::make(ErrorCode::Unsupported, "The application does not let the effect move the playhead.");
}

void Panel::entries(const ChoiceParam& choice, std::vector<ChoiceEntry> entries)
{
	const detail::ParamSpec& spec = context().spec(choice.id);
	std::vector<std::string> names;
	for (const ChoiceEntry& entry : entries) {
		const int row = spec.row(entry.key);
		if (row < 0) {
			detail::logOnce("The menu \"" + spec.key + "\" has no entry \"" + entry.key + "\" to rename.");
			continue;
		}
		// The rows before it keep the names they were declared with.
		for (std::size_t i = names.size(); i <= static_cast<std::size_t>(row); ++i) {
			names.push_back(spec.entries[i].name);
		}
		names[static_cast<std::size_t>(row)] = entry.name;
	}
	if (!names.empty() && host().has(Capability::ChangedEntries)) {
		access_->entries(spec, names);
	}
}

// ---- analysis -----------------------------------------------------------------------------------------

std::optional<Bytes> Records::at(std::int64_t index) const
{
	if (records_ == nullptr) {
		return std::nullopt;
	}
	const auto found = records_->find(index);
	return found != records_->end() ? std::optional<Bytes>(found->second) : std::nullopt;
}

std::optional<Bytes> Records::latest(std::int64_t index) const
{
	if (records_ == nullptr) {
		return std::nullopt;
	}
	const auto after = records_->upper_bound(index);
	return after != records_->begin() ? std::optional<Bytes>(std::prev(after)->second) : std::nullopt;
}

namespace detail {

std::vector<std::int64_t> framesOf(const AnalysisRange& range, const Clip& clip)
{
	const std::int64_t count = std::llround(clip.duration.frames(clip.rate));
	const std::int64_t first = range.first ? range.first->frameIndex(clip.rate) : 0;
	const std::int64_t last = range.last ? range.last->frameIndex(clip.rate) : count - 1;
	std::vector<std::int64_t> frames;
	for (std::int64_t frame = std::max<std::int64_t>(first, 0); frame <= std::min(last, count - 1); ++frame) {
		frames.push_back(frame);
	}
	if (range.backward) {
		std::reverse(frames.begin(), frames.end());
	}
	return frames;
}

Bytes encodeRecords(const RecordMap& records, Rate rate)
{
	tools::FrameData data;
	data.setSpillThreshold(tools::FrameData::kNeverSpill);
	data.frameDuration = 1 / rate.value();
	for (const auto& [frame, record] : records) {
		data.set(static_cast<long>(frame), record);
	}
	return data.encode();
}

std::shared_ptr<const RecordMap> decodeRecords(std::span<const std::uint8_t> bytes)
{
	tools::FrameData data;
	if (tools::FrameData::decode(bytes, {}, data)) {
		return nullptr;
	}
	auto records = std::make_shared<RecordMap>();
	for (const long frame : data.frames()) {
		if (std::optional<Bytes> record = data.at(frame)) {
			records->emplace(frame, *std::move(record));
		}
	}
	return records;
}

}  // namespace detail

// ---- prepare ------------------------------------------------------------------------------------------

namespace detail {

void Plan::finish()
{
	for (const auto& [type, make] : std::exchange(later, {})) {
		kept[type] = make();
	}
}

bool Plan::sameAs(const Plan& other) const
{
	return inputs == other.inputs && output == other.output && passThrough == other.passThrough && dependsOn == other.dependsOn;
}

}  // namespace detail

Prepare::Prepare(const detail::Context& context, const EffectDescriptor& effect, const detail::AreaSource& areas, detail::Plan& plan)
: context_(&context), effect_(&effect), areas_(&areas), plan_(&plan)
{
	const detail::Moment& moment = context.moment;
	plan.output = {0, 0, moment.size.width, moment.size.height};
	if (effect.kind == EffectKind::Generator) {
		return;
	}
	request(kInput);
	if (effect.kind == EffectKind::Transition) {
		request(kNext);
	}
	plan.output = areas.area(0, moment.time).value_or(plan.output);
}

void Prepare::mistake(const std::string& text)
{
	if (plan_->mistake.empty()) {
		plan_->mistake = text;
	}
}

void Prepare::request(Input input, const Request& request)
{
	const Time time = request.time.value_or(this->time());
	if (time != this->time() && !effect_->readsOtherTimes) {
		mistake("prepare names another time, and setup does not state readsOtherTimes");
	}
	ParameterId from = request.from.id;
	if (from != 0 && context_->spec(from).kind != ParamKind::Image) {
		mistake("prepare requests an image from a parameter of another type");
	}
	if (from == 0) {
		if (effect_->kind == EffectKind::Generator) {
			mistake("a generator has no input of its own");
			return;
		}
		from = effect_->kind == EffectKind::Transition && input == kNext ? kNextImageId : 0;
	}
	plan_->inputs[input] = {from, time, request.area.value_or(requested())};
}

std::optional<Rect> Prepare::areaOf(Input input) const
{
	const auto found = plan_->inputs.find(input);
	return found != plan_->inputs.end() ? areas_->area(found->second.from, found->second.time) : std::nullopt;
}

void Prepare::output(const Rect& area)
{
	if (!effect_->changesSize) {
		mistake("prepare calls output, and setup does not state changesSize");
	}
	plan_->output = area;
}

void Prepare::passThrough(Input input)
{
	if (!plan_->inputs.contains(input)) {
		mistake("prepare passes an input through that it did not request");
		return;
	}
	plan_->passThrough = input;
}

// ---- render -------------------------------------------------------------------------------------------

const void* Frame::kept(const void* type) const
{
	const auto found = plan_->kept.find(type);
	if (found == plan_->kept.end()) {
		throw std::logic_error("The render reads a value that prepare did not keep.");
	}
	return found->second.get();
}

void Frame::expect(Input input) const
{
	if (!plan_->inputs.contains(input)) {
		throw std::logic_error("The render reads the input " + std::to_string(input.number) + ", which prepare did not request.");
	}
}

Image Frame::image(Input input) const
{
	expect(input);
	return device_->image(input);
}

Error Frame::run(const Kernel& kernel, const KernelRun& run) const
{
	for (const auto& [key, input] : run.images) {
		expect(input);
	}
	return device_->run(kernel, run);
}

Error Frame::copy(Input input) const
{
	expect(input);
	return device_->copy(input);
}

Error Frame::over(Input input, const Picture& picture, Point center) const
{
	expect(input);
	return picture.empty() ? device_->copy(input) : device_->over(input, picture, center);
}

Error Frame::place(Input input, const std::array<Point, 4>& to, double opacity) const
{
	expect(input);
	return device_->place(input, to, std::clamp(opacity, 0.0, 1.0));
}

Error Frame::dissolve(Input from, Input to, double amount) const
{
	expect(from);
	expect(to);
	return device_->dissolve(from, to, std::clamp(amount, 0.0, 1.0));
}

}  // namespace v0
}  // namespace opengrip
