// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  opengrip.hpp
	@brief The trial of OpenGrip's author API. It is thrown away after `Docs/Trial.md` has its answers.

	An effect sees OpenGrip's conventions only. Positions are full-size square pixels with y up, angles turn
	counterclockwise in degrees, a percentage is a fraction, and colors are premultiplied. The wrapper turns
	them into the conventions of AEGrip's API, which all three libraries offer.
*/
#pragma once

#if defined(OPENGRIP_TRIAL_OFX)
#include "../../hosts/ofx.hpp"
#else
#include "../../hosts/adobe.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace opengrip {

using base::Bytes;
using base::DrawKit;
using base::Error;
using base::ErrorCode;
using base::OverlayColorRole;
using base::OverlayGeometry;
using base::OverlayModifiers;
using base::OverlayPart;
using base::ParameterId;
using base::Point2D;
using base::RGB;
using base::TextStyle;
using base::Value;

/*! A premultiplied color. */
using Pixel = base::PixelF;
/*! A place for an image in a render. The effect's own input is `kInput`. */
using Input = base::LayerRequest;
inline constexpr Input kInput{1};
/*! The incoming picture of a transition. `kInput` is the outgoing one. */
inline constexpr Input kNext{2};

// ---- parameters ---------------------------------------------------------------------------------------

struct NumberParam { ParameterId id{}; };
/*! A fraction, shown as a percentage. */
struct PercentParam { ParameterId id{}; };
/*! Degrees, counterclockwise. */
struct AngleParam { ParameterId id{}; };
struct ToggleParam { ParameterId id{}; };
struct ColorParam { ParameterId id{}; };
/*! A position in full-size square pixels, y up. */
struct PointParam { ParameterId id{}; };
struct TextParam { ParameterId id{}; };
struct ImageParam { ParameterId id{}; };
struct ButtonParam { ParameterId id{}; };

namespace detail {

/*! The size of a pixel grid whose rows count down, and how it lies in full-size square pixels. */
struct Grid {
	double width{0};
	double height{0};
	Point2D scale{1, 1};
	double aspect{1};
	Point2D toImage(Point2D p) const { return {p.x / scale.x * aspect, (height - p.y) / scale.y}; }
	Point2D toGrid(Point2D p) const { return {p.x * scale.x / aspect, height - p.y * scale.y}; }
	static Grid of(const base::RenderInfo& info) { return {double(info.layerWidth), double(info.layerHeight), info.downsample, info.pixelAspect}; }
	static Grid of(const base::ParamReader& params)
	{
		const Point2D size = params.layerSize();
		return {size.x, size.y, {1, 1}, params.pixelAspect()};
	}
};

template <typename Source>
double readValue(const Source& s, const Grid&, NumberParam p) { return s.value(base::FloatSliderParam{p.id}); }
template <typename Source>
double readValue(const Source& s, const Grid&, PercentParam p) { return s.value(base::FloatSliderParam{p.id}) / 100; }
template <typename Source>
double readValue(const Source& s, const Grid&, AngleParam p) { return -s.value(base::AngleParam{p.id}); }
template <typename Source>
bool readValue(const Source& s, const Grid&, ToggleParam p) { return s.value(base::CheckboxParam{p.id}); }
template <typename Source>
RGB readValue(const Source& s, const Grid&, ColorParam p) { return s.value(base::ColorParam{p.id}); }
template <typename Source>
Point2D readValue(const Source& s, const Grid& g, PointParam p) { return g.toImage(s.value(base::PointParam{p.id})); }
template <typename Source>
std::string readValue(const Source& s, const Grid&, TextParam p) { return s.value(base::TextParam{p.id}).text; }

inline Error writeValue(base::ParamWriter& w, NumberParam p, double v) { return w.set(base::FloatSliderParam{p.id}, v); }
inline Error writeValue(base::ParamWriter& w, PercentParam p, double v) { return w.set(base::FloatSliderParam{p.id}, v * 100); }
inline Error writeValue(base::ParamWriter& w, AngleParam p, double v) { return w.set(base::AngleParam{p.id}, -v); }
inline Error writeValue(base::ParamWriter& w, ToggleParam p, bool v) { return w.set(base::CheckboxParam{p.id}, v); }
inline Error writeValue(base::ParamWriter& w, ColorParam p, RGB v) { return w.set(base::ColorParam{p.id}, v); }
inline Error writeValue(base::ParamWriter& w, PointParam p, Point2D v) { return w.set(base::PointParam{p.id}, Grid::of(w).toGrid(v)); }
inline Error writeValue(base::ParamWriter& w, TextParam p, std::string v) { return w.set(base::TextParam{p.id}, base::TextValue(std::move(v))); }

/*! The numbers of what a transition adds. */
inline constexpr ParameterId kProgressId = 4998;
inline constexpr ParameterId kNextId = 4999;

}  // namespace detail

/*! Sets the details of a declared parameter, and converts to its handle. */
template <typename Handle, typename BaseBuilder>
class ParamBuilder {
public:
	ParamBuilder(ParameterId id, BaseBuilder builder) : id_(id), builder_(builder) {}
	operator Handle() const { return Handle{id_}; }  // NOLINT(google-explicit-constructor)
	ParamBuilder& range(double low, double high) { builder_.range(low * unit(), high * unit()); return *this; }
	ParamBuilder& slider(double low, double high) { builder_.slider(low * unit(), high * unit()); return *this; }
	ParamBuilder& defaultValue(double value) requires(!std::same_as<Handle, PointParam> && !std::same_as<Handle, ColorParam> && !std::same_as<Handle, TextParam>)
	{
		builder_.defaultValue(std::same_as<Handle, AngleParam> ? -value : value * unit());
		return *this;
	}
	ParamBuilder& defaultValue(RGB value) requires std::same_as<Handle, ColorParam> { builder_.defaultValue(value); return *this; }
	/*! A fraction of the image, from its lower left corner. */
	ParamBuilder& defaultValue(Point2D value) requires std::same_as<Handle, PointParam> { builder_.defaultValue(Point2D{value.x * 100, 100 - value.y * 100}); return *this; }
	ParamBuilder& defaultValue(std::string value) requires std::same_as<Handle, TextParam> { builder_.defaultValue(base::TextValue(std::move(value))); return *this; }

private:
	static constexpr double unit() { return std::same_as<Handle, PercentParam> ? 100 : 1; }
	ParameterId id_;
	BaseBuilder builder_;
};

/*! Receives the declarations. Each parameter has a number and a key. */
class Parameters {
public:
	explicit Parameters(base::ParamDeclarations& to) : to_(to) {}
	auto number(ParameterId id, const char* key, const char* name) { return make<NumberParam>(id, to_.floatSlider(id, name).key(key).notifies()); }
	auto percent(ParameterId id, const char* key, const char* name) { return make<PercentParam>(id, to_.floatSlider(id, name).key(key).notifies().range(0, 100).display(base::SliderDisplay::Percent)); }
	auto angle(ParameterId id, const char* key, const char* name) { return make<AngleParam>(id, to_.angle(id, name).key(key).notifies()); }
	ToggleParam toggle(ParameterId id, const char* key, const char* name, bool on = false) { to_.checkbox(id, name).key(key).notifies().defaultValue(on); return {id}; }
	auto color(ParameterId id, const char* key, const char* name) { return make<ColorParam>(id, to_.color(id, name).key(key).notifies()); }
	auto point(ParameterId id, const char* key, const char* name) { return make<PointParam>(id, to_.point(id, name).key(key).notifies()); }
	ImageParam image(ParameterId id, const char* key, const char* name) { to_.layer(id, name).key(key); return {id}; }
	ButtonParam button(ParameterId id, const char* key, const char* name) { to_.button(id, name).key(key).label(name); return {id}; }
	/*! The adapter supplies the control of a text and picks its place. */
	auto text(ParameterId id, const char* key, const char* name)
	{
		texts_.emplace_back(id, name);
		return make<TextParam>(id, to_.arbitrary<base::TextValue>(id, name).key(key).notifies().control(int(base::kTextRow.width), int(base::kTextRow.height)));
	}
	/*! A group takes two numbers, because an Adobe project stores its end. */
	void group(ParameterId id, ParameterId endId, const char* name, const std::function<void()>& contents) { to_.topic(id, endId, name, contents); }

	const std::vector<std::pair<ParameterId, std::string>>& texts() const { return texts_; }

private:
	template <typename Handle, typename B>
	static ParamBuilder<Handle, std::remove_cvref_t<B>> make(ParameterId id, B&& builder) { return {id, builder}; }
	base::ParamDeclarations& to_;
	std::vector<std::pair<ParameterId, std::string>> texts_;
};

// ---- declaration --------------------------------------------------------------------------------------

/*! A Slang kernel. It reads and writes premultiplied color. */
class Kernel {
public:
	explicit Kernel(const base::EmbeddedKernel& kernel) : kernel_(kernel, base::KernelAlpha::Premultiplied) {}

private:
	friend class Frame;
	base::FrameKernel kernel_;
};

/*! A frame of an analysis. */
class AnalysisFrame {
public:
	AnalysisFrame(const base::ImageView& image, long index) : image_(image), index_(index) {}
	/*! The frame's number in the clip, from 0. */
	long index() const { return index_; }
	/*! The mean of the premultiplied pixels. */
	Pixel average() const
	{
		double sum[4]{};
		const auto& bounds = image_.desc.bounds;
		const bool straight = image_.desc.premultiplication == base::Premultiplication::Unpremultiplied;
		for (int y = bounds.y1; y < bounds.y2; ++y) {
			for (int x = bounds.x1; x < bounds.x2; ++x) {
				const auto* pixel = image_.pixel(x, y);
				const auto channel = [&](std::size_t c) { return double(base::readComponent(pixel, image_.desc.depth, image_.desc.componentOf(c))); };
				const double alpha = channel(3);
				for (std::size_t c = 0; c < 3; ++c) {
					sum[c] += channel(c) * (straight ? alpha : 1);
				}
				sum[3] += alpha;
			}
		}
		const double count = std::max(1.0, double(bounds.width()) * double(bounds.height()));
		return {float(sum[0] / count), float(sum[1] / count), float(sum[2] / count), float(sum[3] / count)};
	}

private:
	const base::ImageView& image_;
	long index_;
};

/*! What an effect does with each frame of an analysis. The host decides when the frames come. */
class AnalysisPass {
public:
	virtual ~AnalysisPass() = default;
	/*! Measures a frame and gives the record to keep for it. */
	virtual Error frame(const AnalysisFrame& frame, Bytes& record) = 0;
};

struct Analysis {
	std::string key;
	std::function<std::unique_ptr<AnalysisPass>()> make;
};

enum class EffectKind { Filter, Transition };

struct EffectDescriptor {
	/*! The stable name that the identifiers of every host derive from. */
	std::string key;
	std::string name;
	std::string category;
	EffectKind kind{EffectKind::Filter};
	bool variesOverTime{false};
	bool overlay{false};
	/*! Whether every render path has a kernel. */
	bool kernels{false};
	/*! Null for an effect without one. */
	std::shared_ptr<const Analysis> analysis;
};

// ---- render -------------------------------------------------------------------------------------------

using Records = base::FrameData;

/*! Names what a render reads. It can run several times for a frame, and must answer the same each time. */
class Prepare {
public:
	Prepare(base::PreRender& pre, const EffectDescriptor& effect) : pre_(pre), effect_(effect), grid_(detail::Grid::of(pre.info())) {}

	template <typename Handle>
	auto value(Handle handle) const { return detail::readValue(pre_, grid_, handle); }
	double progress() const { return value(PercentParam{detail::kProgressId}); }
	/*! The pixels of the render for each full-size pixel. */
	Point2D scale() const { return grid_.scale; }
	/*! The frame's number in the clip, from 0. */
	long frame() const { return long(pre_.info().frame()); }
	/*! Asks for the part of an image that the output covers. */
	void request(Input input)
	{
		if (input == kNext && effect_.kind == EffectKind::Transition) {
			pre_.request(input, base::LayerParam{detail::kNextId}, pre_.requested());
		} else {
			pre_.request(input, pre_.requested());
		}
	}
	void request(Input input, ImageParam image) { pre_.request(input, base::LayerParam{image.id}, pre_.requested()); }
	template <typename T>
	void keep(T value) { pre_.keep(std::move(value)); }
	/*! The records of the analysis, or null before one ran. */
	std::shared_ptr<const Records> records() const;

private:
	base::PreRender& pre_;
	const EffectDescriptor& effect_;
	detail::Grid grid_;
};

/*! The center of an output pixel. */
struct Place {
	double x{0};
	double y{0};
	int column{0};
	int line{0};  /*!< Counts down. Only the wrapper uses it. */
};

/*! A picture that `prepare` made at the size of the render, such as a text. */
using Picture = std::shared_ptr<const base::ImageBuffer>;

class Frame {
public:
	explicit Frame(const base::RenderFrame& frame) : frame_(frame), grid_(detail::Grid::of(frame.info())) {}

	template <typename Handle>
	auto value(Handle handle) const { return detail::readValue(frame_, grid_, handle); }
	double progress() const { return value(PercentParam{detail::kProgressId}); }
	template <typename T>
	const T& kept() const { return frame_.kept<T>(); }
	/*! The image's size in full-size square pixels. */
	Point2D size() const { return {grid_.width / grid_.scale.x * grid_.aspect, grid_.height / grid_.scale.y}; }
	/*! The color of an input at an output pixel. */
	Pixel at(Input input, const Place& place) const { return frame_.layer(input).at(place.column, place.line).premultiplied(); }
	/*! Computes every output pixel with a CPU render. */
	template <typename Work>
	Error forEachPixel(const Work& work) const
	{
		return frame_.forEachPixel([&](int x, int y) {
			const Point2D at = grid_.toImage({x + 0.5, y + 0.5});
			return work(Place{at.x, at.y, x, y}).straight();
		});
	}
	Error copy(Input input) const { return frame_.copy(input); }
	/*! Draws a picture over an input, with its center at a point. */
	Error over(Input input, const Picture& picture, Point2D center) const
	{
		if (picture == nullptr) {
			return copy(input);
		}
		const base::ImageView view = picture->view();
		const auto& bounds = view.desc.bounds;
		const Point2D middle{center.x * grid_.scale.x / grid_.aspect, center.y * grid_.scale.y};
		const int left = int(std::lround(middle.x - bounds.width() / 2.0));
		const int bottom = int(std::lround(middle.y - bounds.height() / 2.0));
		return forEachPixel([&](const Place& place) {
			const Pixel under = at(input, place);
			const int column = place.column - left;
			const int row = int(grid_.height) - 1 - place.line - bottom;
			if (column < 0 || column >= bounds.width() || row < 0 || row >= bounds.height()) {
				return under;
			}
			const auto* pixel = view.pixel(bounds.x1 + column, bounds.y1 + row);
			const auto read = [&](std::size_t c) { return base::readComponent(pixel, view.desc.depth, c); };
			const float rest = 1 - read(3);
			return Pixel{read(0) + under.r * rest, read(1) + under.g * rest, read(2) + under.b * rest, read(3) + under.a * rest};
		});
	}
	/*! Runs a kernel on the frame's own device. */
	Error run(const Kernel& kernel, std::initializer_list<base::FrameKernel::Input> values) const { return kernel.kernel_.run(frame_, values); }

private:
	const base::RenderFrame& frame_;
	detail::Grid grid_;
};

// ---- changes ------------------------------------------------------------------------------------------

/*! The setters. Only a hook that may write gets one. */
class Writer {
public:
	Writer(base::ParamWriter& writer, std::string effectId) : writer_(writer), effectId_(std::move(effectId)) {}
	template <typename Handle>
	auto value(Handle handle) const { return detail::readValue(writer_, detail::Grid::of(writer_), handle); }
	template <typename Handle, typename V>
	Error set(Handle handle, V value) { return detail::writeValue(writer_, handle, std::move(value)); }
	/*! Replaces the keyframes of a number. A place is a fraction of the clip. Without keys the value stays alone. */
	Error setKeys(PercentParam handle, std::initializer_list<std::pair<double, double>> keys)
	{
		const base::Rational rate = writer_.frameRate();
		const double last = std::round(writer_.duration().frames(rate)) - 1;
		std::vector<std::pair<base::HostTime, double>> out;
		for (const auto& [place, value] : keys) {
			// A place between two frames stays there.
			out.emplace_back(base::HostTime(std::llround(last * place * 1000) * rate.den, rate.num * 1000), value * 100);
		}
		return writer_.setKeys(base::FloatSliderParam{handle.id}, out);
	}
	/*! Names the applied effect for `post`. */
	const std::string& effectId() const { return effectId_; }
	base::ParamWriter& host() { return writer_; }

protected:
	base::ParamWriter& writer_;
	std::string effectId_;
};

/*! Runs a change outside a hook, as a window or a companion application needs it. It runs at once where the host
    allows that, and with the user's next change of the effect elsewhere. */
using PostedChange = std::function<Error(Writer&)>;
void post(const std::string& effectId, PostedChange change);

namespace detail {

/*! What a host adds to the wrapper. An empty function means that the host has no such way. */
struct HostWays {
	/*! Runs a change now. False when the effect is not open. */
	std::function<bool(const std::string& effectId, const PostedChange&)> runNow;
	/*! Asks the host for the frames. They come after the call returns. */
	std::function<Error(const std::string& effectId, bool backward, std::shared_ptr<const Analysis>)> startAnalysis;
	static HostWays& shared()
	{
		static HostWays ways;
		return ways;
	}
};

struct Posted {
	std::mutex mutex;
	std::multimap<std::string, PostedChange> waiting;
	static Posted& shared()
	{
		static Posted posted;
		return posted;
	}
	std::vector<PostedChange> take(const std::string& effectId)
	{
		const std::lock_guard lock(mutex);
		std::vector<PostedChange> out;
		const auto [first, last] = waiting.equal_range(effectId);
		for (auto it = first; it != last; ++it) {
			out.push_back(std::move(it->second));
		}
		waiting.erase(first, last);
		return out;
	}
};

inline std::string recordsKey(const Analysis& analysis) { return "opengrip.analysis." + analysis.key; }

/*! Saves the records of an analysis with the effect. */
inline Error storeRecords(base::ParamWriter& writer, const Analysis& analysis, Records& records)
{
	base::InstanceState state = writer.value(base::kInstanceState);
	state.entries[recordsKey(analysis)] = records.encode();
	return writer.set(base::kInstanceState, state);
}

/*! Runs a pass for the frames as they come. */
class Recorder final : public base::AnalysisPass {
public:
	explicit Recorder(const Analysis& analysis) : pass_(analysis.make()) {}
	Error analyze(const base::ImageView& frame, base::Time, long index, Bytes& record, bool& store) override
	{
		store = true;
		return pass_->frame(AnalysisFrame(frame, index), record);
	}

private:
	std::unique_ptr<opengrip::AnalysisPass> pass_;
};

}  // namespace detail

inline void post(const std::string& effectId, PostedChange change)
{
	const auto& runNow = detail::HostWays::shared().runNow;
	if (runNow && runNow(effectId, change)) {
		return;
	}
	auto& posted = detail::Posted::shared();
	const std::lock_guard lock(posted.mutex);
	posted.waiting.emplace(effectId, std::move(change));
}

inline std::shared_ptr<const Records> Prepare::records() const
{
	if (effect_.analysis == nullptr) {
		return nullptr;
	}
	const Bytes* bytes = pre_.value(base::kInstanceState).find(detail::recordsKey(*effect_.analysis));
	auto records = std::make_shared<Records>();
	return bytes != nullptr && Records::decode(*bytes, {}, *records).ok() ? records : nullptr;
}

/*! A user's change of a parameter, or a click. */
class Change : public Writer {
public:
	Change(base::ParamChange& change, const EffectDescriptor& effect) : Writer(change, change.instance().id()), change_(change), effect_(effect) {}
	template <typename Handle>
	bool is(Handle handle) const { return change_.changed() == handle.id; }
	/*! Starts the analysis and returns. The records are in `Prepare::records` once it has ended. */
	Error startAnalysis(bool backward = false)
	{
		if (const auto& start = detail::HostWays::shared().startAnalysis) {
			return start(effectId(), backward, effect_.analysis);
		}
		const base::Rational rate = change_.frameRate();
		base::AnalysisInput input;
		input.last = std::round(change_.duration().frames(rate)) - 1;
		input.read = [&](base::Time time, const base::InputUse& use) { return change_.readInput(base::HostTime::ofFrame(std::llround(time), rate).value_or(base::HostTime()), use); };
		input.progress = [&](const std::string& title) { return change_.startProgress(title); };
		base::AnalysisRequest request;
		request.backward = backward;
		Records records;
		records.setSpillThreshold(Records::kNeverSpill);
		detail::Recorder recorder(*effect_.analysis);
		const base::AnalysisResult result = base::runAnalysis(input, request, recorder, records);
		return result.error.ok() ? detail::storeRecords(change_, *effect_.analysis, records) : result.error;
	}

private:
	base::ParamChange& change_;
	const EffectDescriptor& effect_;
};

// ---- controls over the image --------------------------------------------------------------------------

/*! The parameters as a control reaches them. */
class OverlayValues {
public:
	explicit OverlayValues(base::UiParameters& params) : params_(params) {}
	double value(NumberParam p) const { return params_.value(base::FloatSliderParam{p.id}); }
	Point2D value(PointParam p) const
	{
		Point2D at;
		static_cast<void>(params_.getPoint(p.id, {}, at));
		return at;
	}
	Error set(NumberParam p, double v) { return params_.set(base::FloatSliderParam{p.id}, v); }
	bool set(PointParam p, Point2D v) { return params_.setPoint(p.id, {}, v); }

private:
	base::UiParameters& params_;
};

class Overlay {
public:
	Overlay(OverlayValues& values, base::EffectControl& control) : values_(values), control_(control) {}
	/*! The values live as long as the parts. */
	OverlayValues& values() { return values_; }
	void add(std::unique_ptr<OverlayPart> part) { control_.addPart(std::move(part)); }

private:
	OverlayValues& values_;
	base::EffectControl& control_;
};

// ---- the effect ---------------------------------------------------------------------------------------

/*! One object exists for an effect in a process. Only the first two hooks may write its members. */
class Effect {
public:
	virtual ~Effect() = default;
	virtual void setup(EffectDescriptor& effect) = 0;
	virtual void declare(Parameters&) {}
	virtual Error changed(Change&) const { return Error::none(); }
	virtual void overlay(Overlay&) const {}
	/*! The default asks for the images the kind of the effect has. */
	virtual Error prepare(Prepare&) const { return Error::none(); }
	virtual Error render(const Frame& frame) const = 0;
};

namespace detail {

template <typename Author>
class HostEffect final : public base::Effect {
public:
	/*! The identifier a host of OpenFX saves. */
	static std::string openfxIdentifier()
	{
		Author author;
		EffectDescriptor effect;
		static_cast<opengrip::Effect&>(author).setup(effect);
		return "org.belisoful.opengrip.trial." + effect.key;
	}
	void setup(base::EffectDescriptor& descriptor) override
	{
		author_.setup(effect_);
		descriptor.name = effect_.name;
		descriptor.matchName = "BELI OG " + effect_.key;
		descriptor.category = effect_.category;
		descriptor.variesOverTime = effect_.variesOverTime;
		descriptor.rendersOnGpu = effect_.kernels;
		descriptor.drawsOverlay = effect_.overlay;
		descriptor.readsTransparentPixels = true;
		if (effect_.analysis != nullptr) {
			descriptor.state = base::InstanceState();
		}
	}
	void declareParams(base::ParamDeclarations& params) override
	{
		Parameters parameters(params);
		if (effect_.kind == EffectKind::Transition) {
			parameters.percent(kProgressId, "transitionProgress", "Transition Completion");
			parameters.image(kNextId, "transitionNext", "Next Image");
		}
		author_.declare(parameters);
		texts_ = parameters.texts();
	}
	Error paramChanged(base::ParamChange& change) const override
	{
		Writer writer(change, change.instance().id());
		for (const PostedChange& posted : Posted::shared().take(writer.effectId())) {
			if (Error error = posted(writer)) {
				return error;
			}
		}
		Change own(change, effect_);
		return author_.changed(own);
	}
	std::unique_ptr<base::EffectControl> createOverlay(base::UiParameters& params) const override
	{
		struct Control final : base::EffectControl {
			explicit Control(base::UiParameters& p) : base::EffectControl(p), values(p) {}
			OverlayValues values;
		};
		auto control = std::make_unique<Control>(params);
		Overlay overlay(control->values, *control);
		author_.overlay(overlay);
		return control;
	}
	std::unique_ptr<base::EffectControl> createControl(ParameterId id, base::UiParameters& params) const override
	{
		for (const auto& [text, title] : texts_) {
			if (text == id) {
				return base::makeTextControl(params, title, false, base::access(params, base::TextParam{id}));
			}
		}
		return nullptr;
	}
	Error preRender(base::PreRender& pre) const override
	{
		Prepare prepare(pre, effect_);
		prepare.request(kInput);
		if (effect_.kind == EffectKind::Transition) {
			prepare.request(kNext);
		}
		pre.resultFrom(kInput);
		return author_.prepare(prepare);
	}
	Error render(const base::RenderFrame& frame) const override { return author_.render(Frame(frame)); }

private:
	Author effectObject_;
	/*! The hooks of an effect can be private. */
	opengrip::Effect& author_{effectObject_};
	EffectDescriptor effect_;
	std::vector<std::pair<ParameterId, std::string>> texts_;
};

}  // namespace detail

}  // namespace opengrip

/*! Makes a class derived from `opengrip::Effect` a plug-in. Place it at global scope, once per file. */
#define OPENGRIP_EFFECT(Class)                                \
	using Class##Host = ::opengrip::detail::HostEffect<Class>; \
	OPENGRIP_HOST_EFFECT(Class##Host)
