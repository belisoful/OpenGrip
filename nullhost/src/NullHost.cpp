// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include <opengrip/nullhost/NullHost.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>

namespace opengrip::nullhost {

using detail::Cells;
using detail::Grid;
using detail::ImageData;
using detail::ParamSpec;
using detail::Stored;

namespace {

Stored between(const ParamSpec& spec, const Stored& from, const Stored& to, double amount)
{
	const auto part = [amount](double a, double b) { return a + (b - a) * amount; };
	if (from.index() != to.index()) {
		return from;
	}
	return std::visit([&](const auto& a) -> Stored {
		using V = std::decay_t<decltype(a)>;
		const V& b = std::get<V>(to);
		if constexpr (std::same_as<V, double>) {
			return part(a, b);
		} else if constexpr (std::same_as<V, int>) {
			return spec.kind == ParamKind::Integer ? static_cast<int>(std::lround(part(a, b))) : a;
		} else if constexpr (std::same_as<V, Point>) {
			return Point{part(a.x, b.x), part(a.y, b.y)};
		} else if constexpr (std::same_as<V, Point3>) {
			return Point3{part(a.x, b.x), part(a.y, b.y), part(a.z, b.z)};
		} else if constexpr (std::same_as<V, RGB>) {
			return RGB{part(a.r, b.r), part(a.g, b.g), part(a.b, b.b)};
		} else if constexpr (std::same_as<V, RGBA>) {
			return RGBA{part(a.r, b.r), part(a.g, b.g), part(a.b, b.b), part(a.a, b.a)};
		} else if constexpr (std::same_as<V, Bytes>) {
			return spec.between ? spec.between(a, b, amount) : a;
		} else {
			return a;
		}
	}, from);
}

Image draw(const Grid& grid, const Cells& cells, const std::function<Pixel(const Place&)>& work)
{
	auto pixels = std::make_shared<std::vector<Pixel>>();
	pixels->reserve(static_cast<std::size_t>(cells.columns()) * static_cast<std::size_t>(cells.rows()));
	for (int row = cells.bottom; row < cells.top; ++row) {
		for (int column = cells.left; column < cells.right; ++column) {
			pixels->push_back(work(grid.place(column, row)));
		}
	}
	const Pixel* first = pixels->data();
	return Image(std::make_shared<const ImageData>(ImageData{grid, cells, first, cells.columns(), std::move(pixels)}));
}

bool same(const Pixel& a, const Pixel& b)
{
	const auto close = [](float x, float y) { return x == y || (std::isnan(x) && std::isnan(y)); };
	return close(a.r, b.r) && close(a.g, b.g) && close(a.b, b.b) && close(a.a, b.a);
}

std::string text(const Question& question)
{
	return " at " + std::to_string(question.time.seconds()) + " s and a scale of " + std::to_string(question.scale.x);
}

}  // namespace

Pixel ramp(Point position, std::int64_t frame)
{
	const auto wave = [frame](double v) { return static_cast<float>(0.5 + 0.4 * std::sin(v + 0.3 * static_cast<double>(frame))); };
	return {wave(position.x * 0.21), wave(position.y * 0.17 + 1), wave((position.x + position.y) * 0.13 + 2), 1};
}

// ---- the project --------------------------------------------------------------------------------------

/*! Reads the project at the time of a hook. */
class NullHost::Project : public detail::Reader {
public:
	explicit Project(const NullHost& host) : host_(host) {}

	Stored read(const ParamSpec& spec, std::optional<Time> at) const override { return valueAt(spec, at.value_or(hookTime())); }
	std::vector<Time> keyTimes(const ParamSpec& spec) const override
	{
		std::vector<Time> times;
		for (const auto& [time, value] : host_.values_.at(spec.id).keys) {
			times.push_back(time);
		}
		return times;
	}
	std::optional<Bytes> saved(const std::string& key) const override { return bytes(detail::stateKey(key)); }
	std::shared_ptr<const detail::RecordMap> records(const std::string& key) const override
	{
		const std::optional<Bytes> data = bytes(detail::recordsKey(key));
		return data ? detail::decodeRecords(*data) : nullptr;
	}

	/*! Hooks run at several times at once, one on each thread. */
	class At {
	public:
		explicit At(Time time) : former_(std::exchange(hookTime(), time)) {}
		~At() { hookTime() = former_; }
		At(const At&) = delete;
		At& operator=(const At&) = delete;

	private:
		Time former_;
	};

protected:
	static Time& hookTime()
	{
		static thread_local Time time;
		return time;
	}

private:
	std::optional<Bytes> bytes(const std::string& key) const
	{
		const auto found = host_.state_.find(key);
		return found != host_.state_.end() ? std::optional<Bytes>(found->second) : std::nullopt;
	}
	Stored valueAt(const ParamSpec& spec, Time time) const
	{
		const Animated& value = host_.values_.at(spec.id);
		if (value.keys.empty()) {
			return value.value;
		}
		const auto after = value.keys.upper_bound(time);
		if (after == value.keys.begin() || after == value.keys.end()) {
			return after == value.keys.end() ? std::prev(after)->second : after->second;
		}
		const auto before = std::prev(after);
		const double length = (after->first - before->first).seconds();
		return between(spec, before->second, after->second, (time - before->first).seconds() / length);
	}
	const NullHost& host_;
};

/*! Reads an older project through `upgrade`, at the time of the hook. */
class NullHost::Upgraded final : public Project {
public:
	Upgraded(const NullHost& host, int schema, const detail::Context& old) : Project(host), values_(host.model_, schema, old) {}
	Stored read(const ParamSpec& spec, std::optional<Time> at) const override { return values_.read(spec, at.value_or(hookTime())); }

private:
	detail::UpgradedReader values_;
};

class NullHost::Access final : public detail::Access {
public:
	explicit Access(NullHost& host) : host_(host) {}

	Stored read(const ParamSpec& spec, std::optional<Time> at) const override { return host_.project_->read(spec, at); }
	std::vector<Time> keyTimes(const ParamSpec& spec) const override { return host_.project_->keyTimes(spec); }
	std::optional<Bytes> saved(const std::string& key) const override { return host_.project_->saved(key); }
	std::shared_ptr<const detail::RecordMap> records(const std::string& key) const override { return host_.project_->records(key); }

	Error write(const ParamSpec& spec, const Stored& value) override
	{
		Animated& param = host_.values_.at(spec.id);
		if (param.keys.empty()) {
			param.value = value;
		} else {
			param.keys[host_.playhead_] = value;
		}
		return Error::none();
	}
	Error writeKeys(const ParamSpec& spec, const std::vector<std::pair<Time, Stored>>& keys) override
	{
		Animated& param = host_.values_.at(spec.id);
		if (keys.empty()) {
			param.value = read(spec, host_.playhead_);
		}
		param.keys.clear();
		for (const auto& [time, value] : keys) {
			param.keys[time] = value;
		}
		return Error::none();
	}
	Error save(const std::string& key, const Bytes& data) override
	{
		host_.state_[detail::stateKey(key)] = data;
		return Error::none();
	}
	void show(const ParamSpec& spec, bool on) override { host_.looks_[spec.id].shown = on; }
	void enable(const ParamSpec& spec, bool on) override { host_.looks_[spec.id].enabled = on; }
	void rename(const ParamSpec& spec, const std::string& name) override { host_.looks_[spec.id].name = name; }
	void entries(const ParamSpec& spec, const std::vector<std::string>& names) override { host_.looks_[spec.id].entries = names; }
	Error analyze(const Analysis& analysis, const AnalysisRange& range) override;
	void message(const std::string& text) override { host_.messages_.push_back(text); }
	std::optional<RGB> pickColor(const std::string&, RGB) override { return std::nullopt; }
	Error movePlayhead(Time time) override
	{
		host_.playhead_ = time;
		return Error::none();
	}

private:
	NullHost& host_;
};

Error NullHost::Access::analyze(const Analysis& analysis, const AnalysisRange& range)
{
	if (!host_.host_.has(Capability::AnalysisFrames)) {
		return Error::make(ErrorCode::Unsupported, "The application gives an analysis no frames.");
	}
	const auto& known = host_.model_.analyses();
	if (std::find(known.begin(), known.end(), &analysis) == known.end()) {
		host_.report("The analysis \"" + analysis.key() + "\" starts, and setup does not name it with uses.");
	}
	const detail::Context context = host_.contextAt({.time = host_.playhead_});
	std::unique_ptr<AnalysisPass> pass;
	if (Error error = detail::guarded([&] { return pass = analysis.maker()(Values(context)), Error::none(); })) {
		return error;
	}
	if (pass == nullptr) {
		return Error::make(ErrorCode::Failed, "The effect failed.", "The analysis made no pass.");
	}
	detail::RecordMap records;
	const Rate rate = host_.options_.clip.rate;
	const Scene& scene = host_.scenes_[0];
	const Grid grid;
	for (const std::int64_t frame : detail::framesOf(range, host_.options_.clip)) {
		const Image image = scene ? draw(grid, detail::covering(grid, {0, 0, host_.options_.size.width, host_.options_.size.height}), [&](const Place& at) { return scene({at.x, at.y}, frame); }) : Image();
		Bytes record;
		if (Error error = detail::guarded([&] { return pass->frame({image, Time::ofFrame(frame, rate), frame}, record); })) {
			return error;
		}
		if (!record.empty()) {
			records[frame] = std::move(record);
		}
	}
	host_.state_[detail::recordsKey(analysis.key())] = detail::encodeRecords(records, rate);
	return detail::EffectModel::ended(*pass, context, *this);
}

// ---- the frames ---------------------------------------------------------------------------------------

class NullHost::Device final : public detail::MemoryDevice {
public:
	Device(const NullHost& host, const Question& question, const detail::Plan& plan, const Cells& output)
	: MemoryDevice(host.model_.descriptor().alpha), host_(host), plan_(plan), output_(output)
	{
		grid_.scale = question.scale;
		pixels_ = std::make_shared<std::vector<Pixel>>(static_cast<std::size_t>(output.columns()) * static_cast<std::size_t>(output.rows()));
		for (const auto& [input, planned] : plan.inputs) {
			images_[input] = load(planned);
		}
	}
	const Grid& grid() const override { return grid_; }
	bool cancelled() const override { return false; }
	Image image(Input input) const override
	{
		const auto found = images_.find(input);
		return found != images_.end() ? found->second : Image();
	}
	Rect whole(Input input) const override
	{
		const auto found = plan_.inputs.find(input);
		return found != plan_.inputs.end() ? host_.area(found->second.from).value_or(Rect{}) : Rect{};
	}
	Error forEachRow(const Row& work) const override
	{
		std::atomic<int> next{output_.bottom};
		std::mutex mutex;
		Error first = Error::none();
		const auto run = [&] {
			const Error error = detail::guarded([&] {
				for (int row = next++; row < output_.top; row = next++) {
					work(row, output_.left, std::span(*pixels_).subspan(static_cast<std::size_t>(row - output_.bottom) * static_cast<std::size_t>(output_.columns()), static_cast<std::size_t>(output_.columns())));
				}
				return Error::none();
			});
			const std::lock_guard lock(mutex);
			if (error && first.ok()) {
				first = error;
			}
		};
		std::thread other(run);
		run();
		other.join();
		return first;
	}
	Error run(const Kernel& kernel, const KernelRun& run) const override
	{
		const auto& known = host_.model_.kernels();
		if (std::find(known.begin(), known.end(), &kernel) == known.end()) {
			host_.report("The kernel \"" + std::string(kernel.embedded().name) + "\" runs, and setup does not name it with uses.");
		}
		for (const std::string& mistake : detail::kernelMistakes(kernel, run)) {
			host_.report(mistake);
		}
		return copy(run.sources.empty() ? Input{} : run.sources.front());
	}
	Image result() const
	{
		return Image(std::make_shared<const ImageData>(ImageData{grid_, output_, pixels_->data(), output_.columns(), pixels_}));
	}

private:
	/*! No more than was requested, so that a request that is too small shows. */
	Image load(const detail::PlannedInput& planned) const
	{
		const std::optional<Rect> whole = host_.area(planned.from);
		if (!whole) {
			return {};
		}
		const auto own = host_.scenes_.find(planned.from);
		const Scene& scene = own != host_.scenes_.end() && own->second ? own->second : host_.scenes_.at(0);
		const std::int64_t frame = planned.time.frameIndex(host_.options_.clip.rate);
		return draw(grid_, detail::covering(grid_, planned.area.intersect(*whole)), [&](const Place& at) { return scene({at.x, at.y}, frame); });
	}
	const NullHost& host_;
	const detail::Plan& plan_;
	Cells output_;
	Grid grid_;
	std::shared_ptr<std::vector<Pixel>> pixels_;
	std::map<Input, Image> images_;
};

// ---- the host -----------------------------------------------------------------------------------------

NullHost::NullHost(std::unique_ptr<Effect> effect, Options options)
: model_(std::move(effect)), options_(std::move(options)), host_({"Null", "1.0", options_.capabilities, nullptr}), project_(std::make_unique<Project>(*this))
{
	static std::atomic<int> count{0};
	id_ = "null-" + std::to_string(++count);
	detail::setLog([this](const std::string& line) {
		if (!quiet_) {
			report(line);
		}
	});
	detail::setPoster([this](const EffectId& id, detail::PostedChange change) {
		if (id != id_) {
			return Posted::Gone;
		}
		if (!host_.has(Capability::WritesAnyTime)) {
			waiting_.push_back(std::move(change));
			return Posted::Waiting;
		}
		Access access(*this);
		detail::Context context = contextAt({.time = playhead_});
		context.reader = &access;
		if (const Error error = detail::guarded([&] {
				Writer writer(context, access);
				return change(writer);
			})) {
			report("A posted change failed: " + error.detail());
		}
		return Posted::Ran;
	});
	for (const std::string& problem : model_.problems()) {
		report(problem);
	}
	if (model_.descriptor().kind != EffectKind::Generator) {
		scenes_[0] = ramp;
	}
	if (model_.descriptor().kind == EffectKind::Transition) {
		scenes_[kNextImageId] = [](Point position, std::int64_t frame) { return ramp({position.y + 7, position.x}, frame); };
	}
	for (const ParamSpec& spec : model_.params().specs()) {
		Stored value = spec.defaultValue;
		if (const Point* fraction = std::get_if<Point>(&value)) {
			value = Point{fraction->x * options_.size.width, fraction->y * options_.size.height};
		}
		values_[spec.id].value = std::move(value);
	}
	if (options_.schema != 0 && options_.schema < model_.descriptor().schema) {
		old_ = contextAt({});
		upgraded_ = std::make_unique<Upgraded>(*this, options_.schema, old_);
	}
	refresh();
}

NullHost::~NullHost()
{
	model_.ended(id_);
	detail::setPoster(nullptr);
	detail::setLog(nullptr);
}

const ParamSpec& NullHost::param(ParameterId id) const
{
	const ParamSpec* spec = model_.params().find(id);
	if (spec == nullptr) {
		throw std::logic_error("The effect has no parameter " + std::to_string(id) + ".");
	}
	return *spec;
}

void NullHost::setStored(ParameterId id, Stored value)
{
	values_[param(id).id] = {std::move(value), {}};
	forgetUpgrade();
}

void NullHost::setStoredKeys(ParameterId id, std::map<Time, Stored> keys)
{
	values_[param(id).id].keys = std::move(keys);
	forgetUpgrade();
}

void NullHost::forgetUpgrade()
{
	if (upgraded_ != nullptr) {
		upgraded_ = std::make_unique<Upgraded>(*this, options_.schema, old_);
	}
}

detail::Context NullHost::contextAt(const Question& question) const
{
	detail::Context context;
	context.params = &model_.params();
	context.reader = upgraded_ != nullptr ? upgraded_.get() : project_.get();
	detail::Moment& moment = context.moment;
	moment.time = question.time;
	moment.frameIndex = question.time.frameIndex(options_.clip.rate);
	moment.clip = options_.clip;
	moment.size = options_.size;
	moment.scale = question.scale;
	moment.draft = question.draft;
	moment.requested = question.requested.value_or(Rect{0, 0, options_.size.width, options_.size.height});
	moment.progress = question.progress;
	moment.effectId = id_;
	moment.host = &host_;
	return context;
}

std::optional<Rect> NullHost::area(ParameterId from) const
{
	const auto connected = [this](ParameterId id) {
		const auto found = scenes_.find(id);
		return found != scenes_.end() && found->second;
	};
	const bool own = connected(from) || (from != 0 && param(from).fallsBackToInput && connected(0));
	return own ? std::optional<Rect>(Rect{0, 0, options_.size.width, options_.size.height}) : std::nullopt;
}

void NullHost::report(const std::string& problem) const
{
	const std::lock_guard lock(mutex_);
	if (seen_.insert(problem).second) {
		problems_.push_back(problem);
	}
}

std::vector<std::string> NullHost::problems() const
{
	const std::lock_guard lock(mutex_);
	return problems_;
}

void NullHost::refresh()
{
	Access access(*this);
	const Project::At at(playhead_);
	model_.refresh(contextAt({.time = playhead_}), access);
}

Error NullHost::change(ParameterId id)
{
	const Project::At at(playhead_);
	Access access(*this);
	const detail::Context context = contextAt({.time = playhead_});
	for (const detail::PostedChange& change : std::exchange(waiting_, {})) {
		if (Error error = detail::guarded([&] {
				Writer writer(context, access);
				return change(writer);
			})) {
			report("A posted change failed: " + error.detail());
		}
	}
	const Error error = model_.changed(context, access, id);
	if (error.code() == ErrorCode::Failed) {
		report("changed failed: " + error.message() + " " + error.detail());
	}
	refresh();
	return error;
}

Error NullHost::finishUpgrade()
{
	if (upgraded_ == nullptr) {
		return Error::none();
	}
	upgraded_ = nullptr;
	Access access(*this);
	const Project::At at(playhead_);
	return detail::writeUpgrade(model_, options_.schema, old_, access);
}

namespace {

class Areas final : public detail::AreaSource {
public:
	explicit Areas(std::function<std::optional<Rect>(ParameterId)> area) : area_(std::move(area)) {}
	std::optional<Rect> area(ParameterId from, Time) const override { return area_(from); }

private:
	std::function<std::optional<Rect>(ParameterId)> area_;
};

}  // namespace

Answer NullHost::ask(const Question& question) const
{
	const Project::At at(question.time);
	Answer answer;
	answer.error = model_.prepare(contextAt(question), Areas([this](ParameterId from) { return area(from); }), answer.plan);
	return answer;
}

Answer NullHost::render(const Question& question) const
{
	const Project::At at(question.time);
	Answer answer = ask(question);
	if (answer.error) {
		return answer;
	}
	Grid grid;
	grid.scale = question.scale;
	const Rect wanted = question.requested ? question.requested->intersect(answer.plan.output) : answer.plan.output;
	// The host asks for what the first answer yields.
	Question exact = question;
	exact.requested = wanted;
	answer = ask(exact);
	if (answer.error) {
		return answer;
	}
	const Device device(*this, exact, answer.plan, detail::covering(grid, wanted));
	answer.error = model_.render(contextAt(exact), answer.plan, device);
	if (answer.error.ok()) {
		answer.image = device.result();
	}
	return answer;
}

// ---- the rules ----------------------------------------------------------------------------------------

namespace {

/*! Whether every pixel of a part is that of the whole. */
bool matches(const Image& part, const Image& whole)
{
	if (part.empty()) {
		return true;
	}
	const ImageData& data = *part.data();
	for (int row = data.cells.bottom; row < data.cells.top; ++row) {
		for (int column = data.cells.left; column < data.cells.right; ++column) {
			const Place at = data.grid.place(column, row);
			if (!same(part.at(at), whole.at(at))) {
				return false;
			}
		}
	}
	return true;
}

/*! The answers must name the same images, whatever part the host wants. */
bool sameQuestion(const detail::Plan& a, const detail::Plan& b)
{
	return a.output == b.output && a.passThrough == b.passThrough && a.dependsOn == b.dependsOn && std::equal(a.inputs.begin(), a.inputs.end(), b.inputs.begin(), b.inputs.end(), [](const auto& x, const auto& y) { return x.first == y.first && x.second.from == y.second.from && x.second.time == y.second.time; });
}

}  // namespace

void NullHost::compare(const Question& question, const std::string& when) const
{
	const std::string where = when + text(question);
	const Answer whole = render(question);
	if (whole.error) {
		report("A render fails" + where + ": " + whole.error.message() + " " + whole.error.detail());
		return;
	}
	const Answer again = ask(question);
	const Answer twice = ask(question);
	if (!again.plan.sameAs(twice.plan)) {
		report("prepare gives two answers to one question" + where + ".");
	}
	const Rect& all = whole.plan.output;
	const Point middle{std::round((all.x1 + all.x2) / 2), std::round((all.y1 + all.y2) / 2)};
	const std::array<Rect, 4> parts{Rect{all.x1, all.y1, middle.x, middle.y}, Rect{middle.x, all.y1, all.x2, middle.y}, Rect{all.x1, middle.y, middle.x, all.y2}, Rect{middle.x, middle.y, all.x2, all.y2}};
	std::array<Answer, 4> answers;
	std::vector<std::thread> threads;
	for (std::size_t i = 0; i < parts.size(); ++i) {
		threads.emplace_back([&, i] {
			Question part = question;
			part.requested = parts[i];
			answers[i] = render(part);
		});
	}
	for (std::thread& thread : threads) {
		thread.join();
	}
	for (const Answer& part : answers) {
		if (part.error) {
			report("A render of a part fails" + where + ": " + part.error.message() + " " + part.error.detail());
		} else if (!sameQuestion(part.plan, whole.plan)) {
			report("prepare gives another answer for a part of the picture" + where + ".");
		} else if (!matches(part.image, whole.image)) {
			report("A part of the picture has other pixels than the whole" + where + ". prepare may request too small an area.");
		}
	}
}

void NullHost::checkPromises() const
{
	const EffectDescriptor& effect = model_.descriptor();
	const Question first{.progress = 0.5};
	const Answer before = render(first);
	if (before.error) {
		return;
	}
	if (effect.kind != EffectKind::Transition && !effect.variesOverTime && !effect.readsOtherTimes) {
		Question later = first;
		later.time = Time::ofFrame(options_.clip.duration.frameIndex(options_.clip.rate) / 2, options_.clip.rate);
		const Answer after = render(later);
		if (after.error.ok() && !matches(after.image, before.image)) {
			report("The picture of a still image changes over time, and setup does not state variesOverTime.");
		}
	}
}

void NullHost::check()
{
	const auto scenes = scenes_;
	const auto values = values_;
	const auto state = state_;
	const Time last = options_.clip.at(1);
	for (const Time time : {Time{}, options_.clip.at(0.37), last}) {
		const double progress = time.seconds() / std::max(last.seconds(), 1e-9);
		for (const double scale : {1.0, 0.5}) {
			compare({.time = time, .scale = {scale, scale}, .progress = progress}, "");
		}
	}
	// A still image and still values.
	for (auto& [id, scene] : scenes_) {
		if (scene) {
			scene = [moving = scene](Point position, std::int64_t) { return moving(position, 0); };
		}
	}
	for (auto& [id, value] : values_) {
		if (!value.keys.empty()) {
			value.value = value.keys.begin()->second;
			value.keys.clear();
		}
	}
	checkPromises();
	checkViews();
	if (model_.descriptor().pixelLocal && scenes_[0]) {
		const Answer before = render({.progress = 0.5});
		const Point center{std::floor(options_.size.width / 2) + 0.5, std::floor(options_.size.height / 2) + 0.5};
		scenes_[0] = [still = scenes_[0], center](Point position, std::int64_t frame) { return position == center ? Pixel{0.9F, 0.1F, 0.6F, 1} : still(position, frame); };
		const Answer after = render({.progress = 0.5});
		const Image others = before.image.empty() ? Image() : draw(before.image.data()->grid, before.image.data()->cells, [&](const Place& at) { return at.x == center.x && at.y == center.y ? before.image.at(at) : after.image.at(at); });
		if (after.error.ok() && before.error.ok() && !matches(others, before.image)) {
			report("An output pixel depends on another input pixel, and setup states pixelLocal.");
		}
	}
	scenes_ = scenes;
	values_ = values;
	checkDamage();
	values_ = values;
	state_ = state;
}

void NullHost::checkViews()
{
	Access access(*this);
	const detail::Context context = contextAt({.time = playhead_});
	ControlValues values(context, access);
	for (const ParamSpec& spec : model_.params().specs()) {
		if (spec.control && model_.control(spec.id, values) == nullptr) {
			report("control makes no view for the parameter \"" + spec.key + "\".");
		}
	}
}

void NullHost::checkDamage()
{
	// The effect may log what it cannot read.
	quiet_ = true;
	const Bytes damaged{0x7F, 3, 0xFF, 0xFF, 1};
	for (auto& [id, value] : values_) {
		if (std::holds_alternative<Bytes>(value.value)) {
			value = {damaged, {}};
		} else if (param(id).kind == ParamKind::Choice) {
			value = {static_cast<int>(param(id).entries.size()) + 3, {}};
		}
	}
	for (const detail::StateEntryBase* entry : model_.entries()) {
		state_[detail::stateKey(entry->key())] = damaged;
	}
	for (const Analysis* analysis : model_.analyses()) {
		state_[detail::recordsKey(analysis->key())] = damaged;
	}
	const Answer answer = render({.progress = 0.5});
	detail::RecordMap strange;
	strange[0] = damaged;
	strange[1] = {};
	for (const Analysis* analysis : model_.analyses()) {
		state_[detail::recordsKey(analysis->key())] = detail::encodeRecords(strange, options_.clip.rate);
	}
	const Answer other = render({.progress = 0.5});
	quiet_ = false;
	if (answer.error || other.error) {
		const Error& error = answer.error ? answer.error : other.error;
		report("A render fails over saved data that is damaged: " + error.message() + " " + error.detail());
	}
}

}  // namespace opengrip::nullhost
