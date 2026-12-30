# The OpenGrip API

Date: 2026-12-29. Status: **accepted by the developer on 2026-12-29.** The null host, the native OpenFX adapter, and its
build function exist, except for the gaps in section 18. The report and the other adapters are not built yet. The text describes how they work once they are.

This is the first half of step 3 in [the plan](Plan.md). It fixes the names, types, and rules of the C++ API that an effect
is written against. It starts from the form that [the trial](Trial.md) proved in three mini hosts, and from what the 54
examples need. Section 17 lists what changed since the trial.

## 1. The six choices

These choices are hard to change once an effect has shipped, or they differ from the first plan. The developer accepted all six.

| # | Choice | Why | Section |
| --- | --- | --- | --- |
| 1 | Author numbers run from 1 to **4900**, not 4999. The extra number that Adobe needs for a group, an alpha, or a depth is always the parameter's number plus 5000 | The author states one number everywhere, and saved Adobe projects stay valid by a fixed rule | 5 |
| 2 | A menu is saved **by position on every host**, OpenFX included. Entries are only appended | One rule for all hosts. Resolve reports that it has no menu that saves a key | 5 |
| 3 | The hooks `created`, `restored`, and `ended` of the plan are **left out** | Adobe cannot write a parameter in them. The examples use them only to attach click actions, models, and editors, which have other places here. `PerEffect` covers objects that live with an applied effect | 4, 9 |
| 4 | Paths, curves, gradients, levels, overlay parts, and views are **the host library's own types**, under a closed list of names in OpenGrip | The plan forbids a second copy of the tools and also a host library's header in the SDK. Both cannot hold today. One header, `opengrip/tools.hpp`, is the exception | 12 |
| 5 | Straight color and linear light are set **for the whole effect**, not for each kernel or image | One place to state it, and one conversion | 3, 7 |
| 6 | An effect in OpenGrip has **nine hooks**, and only `setup` and `render` are required | Everything else has a default | 4 |

## 2. Two effects

A transition. Its kind adds the second image and the progress, and the default `prepare` asks for both images.

```cpp
// example
class Wipe final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "wipe";
		effect.name = "Wipe";
		effect.category = "Examples";
		effect.kind = EffectKind::Transition;
	}
	void declare(Parameters& params) override
	{
		angle_ = params.angle(1, "angle", "Angle");
		softness_ = params.number(2, "softness", "Softness").range(0, 1).defaultValue(0.1);
	}
	Error render(const Frame& frame) const override
	{
		const double turn = frame.value(angle_) * std::numbers::pi / 180;
		const double dx = std::cos(turn);
		const double dy = std::sin(turn);
		const double softness = std::max(frame.value(softness_), 1e-6);
		const Size size = frame.size();
		// The edge runs over the image along the angle, from 0 to 1.
		const double low = std::min(dx, 0.0) + std::min(dy, 0.0);
		const double span = std::abs(dx) + std::abs(dy);
		const double edge = frame.progress() * (1 + softness);
		const Image next = frame.image(kNext);
		return frame.forEachPixel(kInput, [&](const Pixel& from, const Place& at) {
			const double along = (at.x / size.width * dx + at.y / size.height * dy - low) / span;
			return mix(from, next.at(at), std::clamp((edge - along) / softness, 0.0, 1.0));
		});
	}

	AngleParam angle_;
	NumberParam softness_;
};
OPENGRIP_EFFECT(Wipe)
```

A measured filter with a kernel. The parts it uses are members, and `setup` names them.

```cpp
// example
OPENGRIP_DECLARE_KERNEL(EqualizeKernel);

/*! Keeps the brightness of each frame. */
class BrightnessPass final : public AnalysisPass {
	Error frame(const AnalysisFrame& frame, Bytes& record) override
	{
		const Pixel mean = frame.image.average();
		ByteWriter(record).f64(mean.r * 0.2126 + mean.g * 0.7152 + mean.b * 0.0722);
		return Error::none();
	}
};

class Brightness final : public Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "brightness";
		effect.name = "Brightness";
		effect.category = "Examples";
		effect.variesOverTime = true;
		effect.uses(kernel_).uses(analysis_);
	}
	void declare(Parameters& params) override
	{
		wanted_ = params.number(1, "wanted", "Brightness").range(0, 10).slider(0, 1).defaultValue(0.5);
		start_ = params.button(2, "start", "Analyze");
	}
	Error changed(Change& change) const override { return change.is(start_) ? change.startAnalysis(analysis_) : Error::none(); }
	Error prepare(Prepare& prepare) const override
	{
		double measured = 0;
		if (const std::optional<Bytes> record = prepare.records(analysis_).at(prepare.frameIndex())) {
			ByteReader(*record).f64(measured);
		}
		prepare.keep(measured > 0 ? prepare.value(wanted_) / measured : 1.0);
		return Error::none();
	}
	Error render(const Frame& frame) const override { return frame.run(kernel_, {{"gain", frame.kept<double>()}}); }

	Kernel kernel_{OPENGRIP_KERNEL(EqualizeKernel)};
	Analysis analysis_{"brightness", [](const Values&) { return std::make_unique<BrightnessPass>(); }};
	NumberParam wanted_;
	ButtonParam start_;
};
OPENGRIP_EFFECT(Brightness)
```

## 3. Values and conventions

An effect sees the same conventions on every host. The adapter converts.

| Subject | Convention |
| --- | --- |
| Positions | Full-size square pixels. The origin is the lower left corner of the image the effect is on, and y points up |
| Angles | Degrees, counterclockwise |
| Percentages | Fractions. 1 is 100 percent |
| Pixels in a render | 32-bit float RGBA, color times alpha. `EffectDescriptor::alpha` asks for straight color |
| Color parameters | Straight color |
| Encoding | Display values. The part `LinearLight` asks for linear light |
| Time | Rational, from the start of the clip the effect is on |
| Lengths in pixels | Stated at full size. `scale()` gives the pixels of this render for each full-size pixel |

```cpp
// opengrip/values.hpp
using Bytes = std::vector<std::uint8_t>;

struct Point {
	double x{0}, y{0};
	constexpr Point() = default;
	constexpr Point(double x, double y) : x(x), y(y) {}
	/*! To and from any other structure with just these members, such as a tool's point. */
	template <detail::SameMembers<Point> T> constexpr Point(const T& other);
	template <detail::SameMembers<Point> T> constexpr operator T() const;
	friend constexpr bool operator==(const Point&, const Point&) = default;
};
struct Point3 {
	double x{0}, y{0}, z{0};
	constexpr Point3() = default;
	constexpr Point3(double x, double y, double z) : x(x), y(y), z(z) {}
	template <detail::SameMembers<Point3> T> constexpr Point3(const T& other);
	template <detail::SameMembers<Point3> T> constexpr operator T() const;
	friend constexpr bool operator==(const Point3&, const Point3&) = default;
};
struct Size {
	double width{0}, height{0};
	friend constexpr bool operator==(const Size&, const Size&) = default;
};
/*! `x2` and `y2` are outside. */
struct Rect {
	double x1{0}, y1{0}, x2{0}, y2{0};
	constexpr Rect() = default;
	constexpr Rect(double x1, double y1, double x2, double y2) : x1(x1), y1(y1), x2(x2), y2(y2) {}
	template <detail::SameMembers<Rect> T> constexpr Rect(const T& other);
	template <detail::SameMembers<Rect> T> constexpr operator T() const;
	/*! 0 when the edges are the wrong way round, as for `height`. */
	double width() const;
	double height() const;
	bool empty() const;
	/*! An empty one stays empty. */
	Rect grown(double by) const;
	/*! `Rect{}` when the two do not meet. */
	Rect intersect(const Rect& other) const;
	/*! An empty one counts for nothing. */
	Rect unite(const Rect& other) const;
	friend constexpr bool operator==(const Rect&, const Rect&) = default;
};
struct RGB {
	double r{0}, g{0}, b{0};
	constexpr RGB() = default;
	constexpr RGB(double r, double g, double b) : r(r), g(g), b(b) {}
	template <detail::SameMembers<RGB> T> constexpr RGB(const T& other);
	template <detail::SameMembers<RGB> T> constexpr operator T() const;
	friend constexpr bool operator==(const RGB&, const RGB&) = default;
};
struct RGBA {
	double r{0}, g{0}, b{0}, a{1};
	constexpr RGBA() = default;
	constexpr RGBA(double r, double g, double b, double a = 1) : r(r), g(g), b(b), a(a) {}
	template <detail::SameMembers<RGBA> T> constexpr RGBA(const T& other);
	template <detail::SameMembers<RGBA> T> constexpr operator T() const;
	friend constexpr bool operator==(const RGBA&, const RGBA&) = default;
};
/*! A color in a render. It never converts from or to an `RGBA`, which is straight. */
struct Pixel {
	float r{0}, g{0}, b{0}, a{0};
	friend constexpr bool operator==(const Pixel&, const Pixel&) = default;
};
Pixel mix(const Pixel& from, const Pixel& to, double amount);

/*! Both numbers are above 0. */
struct Rate {
	std::int32_t numerator{24}, denominator{1};
	double value() const;
	/*! By value: 30000/1000 is 30/1. */
	friend bool operator==(Rate a, Rate b);
};
struct Time {
	std::int64_t value{0};
	/*! Ticks in a second, above 0. */
	std::int32_t scale{1};
	static Time ofFrame(std::int64_t frame, Rate rate);
	/*! A place between two frames stays there. */
	static Time ofFrames(double frames, Rate rate);
	double seconds() const;
	double frames(Rate rate) const;
	/*! The number of the frame, by the rule below. Saved data may use it. */
	std::int64_t frameIndex(Rate rate) const;
	friend Time operator+(Time a, Time b);
	friend Time operator-(Time a, Time b);
	/*! By value: 1/2 is 2/4. */
	friend std::weak_ordering operator<=>(Time a, Time b);
	friend bool operator==(Time a, Time b);
};
/*! The clip the effect is on. */
struct Clip {
	Time duration;
	Rate rate;
	/*! A place in the clip: 0 is its first frame, and 1 is its last. */
	Time at(double place) const;
};

/*! The numbers never change. A later version can add some. */
enum class ErrorCode : std::int32_t {
	None = 0,
	Failed = 1,
	Cancelled = 2,
	Unsupported = 3,
	InvalidValue = 4,
	UnreadableData = 5,  /*!< Saved bytes or a file that nothing can be made of. */
	NotFound = 6,
	WrongHook = 7,       /*!< A call that this hook does not allow. */
	Memory = 8,
};
class [[nodiscard]] Error {
public:
	static Error none();
	static Error make(ErrorCode code, std::string message, std::string detail = {});
	/*! From an error of the host library, so that a hook can return one. */
	template <detail::ToolError T> Error(const T& error);
	bool ok() const;
	/*! True for an error. */
	explicit operator bool() const;
	ErrorCode code() const;
	/*! For the user. */
	const std::string& message() const;
	/*! For the log. */
	const std::string& detail() const;
};

/*! Little-endian, in the notation of GripTruck's `Formats.md`. */
class ByteWriter {
public:
	explicit ByteWriter(Bytes& out);
	void u8(std::uint8_t v);
	void u16(std::uint16_t v);
	void u32(std::uint32_t v);
	void i32(std::int32_t v);
	/*! 64 bits, low half first. */
	void u64(std::uint64_t v);
	void i64(std::int64_t v);
	void f32(float v);
	void f64(double v);
	void text(std::string_view v);
	void bytes(std::span<const std::uint8_t> v);
};
/*! A read without enough data answers false and leaves its argument alone. Every read after it fails too. */
class ByteReader {
public:
	explicit ByteReader(std::span<const std::uint8_t> in);
	bool u8(std::uint8_t& v);
	bool u16(std::uint16_t& v);
	bool u32(std::uint32_t& v);
	bool i32(std::int32_t& v);
	bool u64(std::uint64_t& v);
	bool i64(std::int64_t& v);
	bool f32(float& v);
	bool f64(double& v);
	bool text(std::string& v);
	bool bytes(Bytes& v);
	/*! Everything was read, and no read failed. */
	bool done() const;
};
```

These few types are OpenGrip's own and provisional. If the basic types move to GripTruck, it keeps these names, so effects do
not change.

### Time and frame numbers

Records are saved under a frame's number, so the rule for it is part of the saved data. It is the same on every host:

- **The adapter hands over an exact time** (`Time::ofFrame`) wherever it knows the frame. An effect does not see the rounded time
  of a host there.
- **`frameIndex` adds half a tick from a scale of 600 up**, then takes the frame that contains the time. Such a scale is a host's own
  clock, and the host rounded the frame's time to its nearest tick. Below 600 the time counts as exact. This is FxGrip's rule.
- **`frames` adds nothing.** It gives the exact place.

The first 2000 frames at ten rates from 23.976 to 120, each time rounded to the nearest tick, gave these mistakes in a prototype:

| Scale | Without the half tick, at the worst rate | With it, at all ten |
| --- | --- | --- |
| 600 | 995 | 0 |
| 2400 | 980 | 0 |
| 24000, 48000 | 800 | 0 |
| 30000, 90000 | 750 | 0 |

No rule is right for a time that a host rounded down, so an adapter for such a host has to find the frame in another way.

Other rules for times:

- Two times or rates compare by value, exactly. The prototype does it without a 128-bit number, which one of the compilers lacks.
- `+` and `-` are exact and reduced where the scale fits 32 bits. Another result is rounded to the nearest tick of the finer scale.
- A host time with more ticks in a second than 32 bits hold is reduced first and rounded last. Whole frames stay exact.
- A host time that is invalid or without an end never reaches an effect. A render ends with an error, and `clip()` gives nothing.
- A scale or a rate of 0 or below in the effect's own code is a mistake. It counts as 1, and the null host reports it.

## 4. The effect

One object of the class exists for an effect in a process. `setup` and `declare` run once, before everything else, and may
write its members. Every other hook is `const` and can run on several threads at once.

| Hook | When it runs | What it may do |
| --- | --- | --- |
| `setup` | Once, also while the plug-in is built | State what the effect is. It must not depend on the machine |
| `declare` | Once, also while the plug-in is built | Declare the parameters, in the order they show |
| `upgrade` | A project from an older `schema` opens | Read old values and give new ones |
| `changed` | The user changed a parameter or clicked a button | Read, write, and start an analysis |
| `refresh` | After a change, and after a project opens | Hide, disable, and rename parameters. It writes no value |
| `prepare` | Before a render, often several times for a frame | Name what the render reads and yields |
| `render` | Once for each frame or tile | Write the output. It reads only what `prepare` named |
| `overlay` | The controls over the image open | Add parts that draw and that the user drags |
| `control` | The row of a parameter with a view of its own opens | Make the view |

```cpp
// opengrip/effect.hpp
enum class EffectKind {
	Filter,
	Generator,   /*!< Without `kInput`. */
	Transition,  /*!< With `kNext` and `progress()`. */
};
enum class Alpha { Premultiplied, Straight };
/*! Up to 127, 15, and 15, which is what Adobe stores. */
struct Version { unsigned major{1}, minor{0}, patch{0}; };

/*! The identifiers a project saves. An empty one follows from the product and the key (section 13). */
struct HostIds {
	std::string fxplug;       /*!< A UUID. */
	std::string openfx;
	unsigned openfxMajor{1};  /*!< A new number is a new effect to an OpenFX host. */
	std::string adobe;        /*!< The match name, up to 31 bytes. */
};

/*! Something an effect uses: a kernel, an analysis, saved data, a feature. It is a member of the effect. */
class Part;

struct EffectDescriptor {
	std::string key;        /*!< Letters, digits, and `_`. It never changes after a release. */
	std::string name;
	std::string shortName;  /*!< For Adobe, when `name` is longer than 31 bytes. */
	std::string category;
	std::string about;
	Version version;
	int schema{1};          /*!< Raised when older projects need `upgrade`. */
	HostIds ids;
	EffectKind kind{EffectKind::Filter};
	Alpha alpha{Alpha::Premultiplied};

	bool variesOverTime{false};    /*!< The picture changes from frame to frame with the same values. */
	bool readsOtherTimes{false};   /*!< `prepare` names another time. */
	bool changesSize{false};       /*!< `prepare` calls `output`. */
	bool pixelLocal{false};        /*!< An output pixel depends on the same input pixel alone. */
	bool readsHiddenColor{false};  /*!< The effect shows color under a transparent alpha. */
	bool drawsOverlay{false};

	EffectDescriptor& uses(Part& part);
	/*! The build fails for a host without it. */
	EffectDescriptor& needs(Capability capability);
};

class Effect {
public:
	Effect() = default;
	virtual ~Effect() = default;
	Effect(const Effect&) = delete;
	Effect& operator=(const Effect&) = delete;

	virtual void setup(EffectDescriptor& effect) = 0;
	virtual void declare(Parameters& params);
	virtual Error upgrade(int fromSchema, Upgrade& values) const;
	virtual Error changed(Change& change) const;
	virtual void refresh(Panel& panel) const;
	virtual Error prepare(Prepare& prepare) const;
	virtual Error render(const Frame& frame) const = 0;
	virtual void overlay(Overlay& overlay) const;
	virtual std::unique_ptr<View> control(ParameterId id, ControlValues& values) const;
};
```

- The flags are promises that a host caches by. A wrong one shows an old picture. The null host checks what it can: a
  request for another time without `readsOtherTimes` is an error.
- `upgrade` is a function of the old values. The render uses its result at once. The project gets it as soon as the
  host accepts a write, which on Adobe is the user's next change.
- An exception that leaves a hook becomes `ErrorCode::Failed`. It never reaches the host.

## 5. Parameters

A parameter has a number, a key, and a name: `params.number(2, "softness", "Softness")`.

| | Saved by | Rule |
| --- | --- | --- |
| Number | FxPlug, Adobe | 1 to 4900. It never changes |
| Key | OpenFX, presets, cases | Letters, digits, and `_`, and not a name OpenFX reserves. It never changes |
| Name | Nobody | Free. Over 31 bytes it needs `shortName` |

| Numbers | Use |
| --- | --- |
| 1 to 4900 | The author's |
| 4901 to 5000 | OpenGrip's own: the progress of a transition is 4901, and its second image is 4902. A parameter here never needs an extra number |
| 5001 to 9900 | The parameter's number plus 5000: the end of a group, the alpha of a color, the depth of a 3D point, the button of a window |
| 9901 to 9999 | The host libraries' |

The libraries use the last range from 9980 today: FxGrip's licensing starts there and reaches 9992, and all three have fixed
numbers from 9990 or 9991 on. The space from 9901 lets a library move or add some.

A product that moves from another library can have saved other numbers. That case needs numbers stated by hand, and it is
left for later (section 18).

```cpp
// opengrip/parameters.hpp
using ParameterId = std::uint32_t;
enum class ParamKind { Number, Percent, Integer, Angle, Toggle, Choice, Color, ColorAlpha, Point, Point3, Text, Font, PathValue, CurvesValue, GradientValue, LevelsValue, Custom, Image, Button, ViewRow, Group };

/*! A declared parameter. `Value` is what a read gives. */
template <typename V, ParamKind K>
struct Param {
	using Value = V;
	ParameterId id{0};
};
using NumberParam = Param<double, ParamKind::Number>;
using PercentParam = Param<double, ParamKind::Percent>;          /*!< A fraction, shown as a percentage. */
using IntegerParam = Param<int, ParamKind::Integer>;
using AngleParam = Param<double, ParamKind::Angle>;
using ToggleParam = Param<bool, ParamKind::Toggle>;
using ChoiceParam = Param<std::string, ParamKind::Choice>;       /*!< The key of the entry. */
using ColorParam = Param<RGB, ParamKind::Color>;
using ColorAlphaParam = Param<RGBA, ParamKind::ColorAlpha>;
using PointParam = Param<Point, ParamKind::Point>;
using Point3Param = Param<Point3, ParamKind::Point3>;
using TextParam = Param<std::string, ParamKind::Text>;
using FontParam = Param<std::string, ParamKind::Font>;           /*!< The family's name. Empty is the system's font. */
using PathParam = Param<Path, ParamKind::PathValue>;
using CurvesParam = Param<Curves, ParamKind::CurvesValue>;
using GradientParam = Param<Gradient, ParamKind::GradientValue>;
using LevelsParam = Param<Levels, ParamKind::LevelsValue>;
template <Saved T> using CustomParam = Param<T, ParamKind::Custom>;
using ImageParam = Param<void, ParamKind::Image>;
using ButtonParam = Param<void, ParamKind::Button>;
using ViewParam = Param<void, ParamKind::ViewRow>;                  /*!< A row that shows a view and holds no value. */
using GroupParam = Param<void, ParamKind::Group>;

struct ChoiceEntry { std::string key, name; };

/*! Sets the details, and converts to the handle. */
template <typename Handle>
class ParamBuilder {
public:
	operator Handle() const;
	/*! The value of a new effect. A point takes a fraction of the image, and a menu takes a key. */
	template <typename V> ParamBuilder& defaultValue(V value);
	/*! What a project from before this parameter gets, where the default would change its picture. */
	template <typename V> ParamBuilder& valueInOldProjects(V value);
	ParamBuilder& range(double low, double high);
	ParamBuilder& slider(double low, double high);
	ParamBuilder& decimals(int count);
	ParamBuilder& animates(bool on);
	ParamBuilder& hidden();
	ParamBuilder& collapsed();
	ParamBuilder& shortName(std::string name);
	ParamBuilder& hint(std::string text);
	/*! The effect makes the control, in `Effect::control`. */
	ParamBuilder& control(Size size);
	/*! Without a chosen image, the parameter gives the effect's own input. */
	ParamBuilder& fallsBackToInput();
};

class Parameters {
public:
	ParamBuilder<NumberParam> number(ParameterId id, std::string key, std::string name);
	ParamBuilder<PercentParam> percent(ParameterId id, std::string key, std::string name);
	ParamBuilder<IntegerParam> integer(ParameterId id, std::string key, std::string name);
	ParamBuilder<AngleParam> angle(ParameterId id, std::string key, std::string name);
	ParamBuilder<ToggleParam> toggle(ParameterId id, std::string key, std::string name);
	ParamBuilder<ChoiceParam> choice(ParameterId id, std::string key, std::string name, std::vector<ChoiceEntry> entries);
	ParamBuilder<ColorParam> color(ParameterId id, std::string key, std::string name);
	ParamBuilder<ColorAlphaParam> colorAlpha(ParameterId id, std::string key, std::string name);
	ParamBuilder<PointParam> point(ParameterId id, std::string key, std::string name);
	ParamBuilder<Point3Param> point3(ParameterId id, std::string key, std::string name);
	ParamBuilder<TextParam> text(ParameterId id, std::string key, std::string name);
	ParamBuilder<FontParam> font(ParameterId id, std::string key, std::string name);
	ParamBuilder<PathParam> path(ParameterId id, std::string key, std::string name);
	ParamBuilder<CurvesParam> curves(ParameterId id, std::string key, std::string name, std::vector<CurveChannel> channels);
	ParamBuilder<GradientParam> gradient(ParameterId id, std::string key, std::string name);
	ParamBuilder<LevelsParam> levels(ParameterId id, std::string key, std::string name);
	template <Saved T> ParamBuilder<CustomParam<T>> custom(ParameterId id, std::string key, std::string name);
	ParamBuilder<ImageParam> image(ParameterId id, std::string key, std::string name);
	ParamBuilder<ButtonParam> button(ParameterId id, std::string key, std::string name);
	ParamBuilder<ViewParam> view(ParameterId id, std::string key, std::string name, Size size);
	ParamBuilder<GroupParam> group(ParameterId id, std::string key, std::string name, const std::function<void()>& contents);
	/*! An earlier release had this parameter. Nothing uses its number or key again. */
	void retired(ParameterId id, std::string key);
};
```

- `range`, `slider`, and `decimals` are for numbers, percentages, and integers. A detail that the type does not have fails
  the build.
- Text, font, path, curves, gradient, and levels bring their control. The adapter picks its place.
- A gradient starts from black to white.
- A menu's rows are saved by position, so a release only appends entries. An entry that is no longer offered stays in the
  list.
- A project from a newer release can hold a position past the last entry. Every read then gives the key of the default entry,
  in every hook and on every host, and the log says so once. The read writes nothing. The saved position stays until the user
  chooses an entry or a hook calls `set`, so the newer release finds it again. The menu itself can show an empty row.

### Saved types

A custom parameter and saved data hold a type of the author's that satisfies `Saved`:

```cpp
// opengrip/saved.hpp
template <typename T>
concept Saved = std::default_initializable<T> && std::equality_comparable<T> && requires(const T& value, T& out, ByteWriter& writer, ByteReader& reader) {
	{ T::kVersion } -> std::convertible_to<std::uint16_t>;
	{ value.encode(writer) } -> std::same_as<void>;
	{ T::decode(reader, std::uint16_t{}, out) } -> std::same_as<bool>;
};
```

- `decode` gets the version that wrote the data. Data from a newer version stays in the project untouched until the
  effect writes the entry.
- `decode` has to read everything. False or bytes left over make the entry unreadable: a read gives `T{}`, and for a parameter its
  default. The log says so, and the bytes stay in the project until the effect or the user writes the entry.
- A member that is a `Point`, a `Time`, or another type of section 3 works in a defaulted `==`. `encode` writes its numbers one by
  one.
- A type with `static T interpolate(const T& a, const T& b, double t)` moves between keyframes. Another one keeps its value until
  the next keyframe.

## 6. `prepare`

`prepare` names the images a render reads and the area it yields. A render gets nothing else.

```cpp
// opengrip/prepare.hpp
/*! The effect's name for an image it reads. An author's own start at 10. */
struct Input { int number{0}; };
inline constexpr Input kInput{1};
/*! The incoming image of a transition. `kInput` is the outgoing one. */
inline constexpr Input kNext{2};

struct Request {
	std::optional<Rect> area{};  /*!< Without one: the part of the output the host wants. */
	std::optional<Time> time{};  /*!< Without one: the time of the render. */
	ImageParam from{};           /*!< Without one: the effect's own input. */
};

class Prepare {
public:
	template <typename Handle> typename Handle::Value value(const Handle& handle) const;
	template <typename Handle> typename Handle::Value valueAt(const Handle& handle, Time time) const;
	Records records(const Analysis& analysis) const;
	/*! 0 to 1, in a transition. */
	double progress() const;

	Time time() const;
	std::int64_t frameIndex() const;
	/*! Nothing where the host does not tell, as Premiere Pro's GPU path. */
	std::optional<Clip> clip() const;
	Size size() const;
	Point scale() const;
	bool draft() const;
	/*! The part of the output the host wants now. */
	Rect requested() const;
	const EffectId& effectId() const;
	const Host& host() const;

	/*! A second request for the same input replaces the first. */
	void request(Input input, const Request& request = {});
	void release(Input input);
	/*! What a requested image covers. Nothing while the host does not know it. */
	std::optional<Rect> areaOf(Input input) const;
	/*! What the picture covers. It must not depend on `requested`. */
	void output(const Rect& area);
	/*! The picture is this input, unchanged. `render` does not run where the host can take it. */
	void passThrough(Input input);

	/*! Keeps a value for the render, one for each type. */
	template <typename T> void keep(T value);
	/*! Keeps what `make` returns. It runs once, and only when a render follows. */
	template <typename T, typename Make> void keepLater(Make make);
	/*! The picture also depends on these bytes, such as the date of a file. */
	void dependsOn(std::span<const std::uint8_t> bytes);
};
```

Rules:

- **The same question gets the same answer.** Hosts ask up to four times for a frame: for the area, the parts, the times, and
  the render. The null host asks twice with different parts and compares.
- **Work goes into `keepLater`.** A text image or a table is expensive to make for every question. The function gets no
  access to the host, so it captures the values it needs.
- **Before `prepare`** the inputs of the effect's kind are requested, and the output is the area of `kInput`, or the frame
  for a generator. An effect that needs no more writes no `prepare`.
- An unset image parameter gives an empty image, and `areaOf` gives nothing.

An average over a shutter, with a request for each sample:

```cpp
// example
class Trail final : public Effect {
	static constexpr int kFirst = 10;
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "trail";
		effect.name = "Trail";
		effect.category = "Examples";
		effect.readsOtherTimes = true;
	}
	void declare(Parameters& params) override
	{
		shutter_ = params.number(1, "shutter", "Shutter").range(0, 100).slider(0, 2).defaultValue(1);
		samples_ = params.integer(2, "samples", "Samples").range(1, 64).defaultValue(4);
	}
	Error prepare(Prepare& prepare) const override
	{
		const std::optional<Clip> clip = prepare.clip();
		const double open = prepare.value(shutter_);
		if (open == 0 || !clip) {
			prepare.passThrough(kInput);
			return Error::none();
		}
		const int count = prepare.value(samples_);
		for (int i = 0; i < count; ++i) {
			const double frame = double(prepare.frameIndex()) + open * ((i + 0.5) / count - 0.5);
			prepare.request(Input{kFirst + i}, {.time = Time::ofFrame(std::llround(frame), clip->rate)});
		}
		return Error::none();
	}
	Error render(const Frame& frame) const override
	{
		std::vector<Image> images;
		for (int i = 0; i < frame.value(samples_); ++i) {
			images.push_back(frame.image(Input{kFirst + i}));
		}
		return frame.forEachPixel([&](const Place& at) {
			Pixel sum;
			for (const Image& image : images) {
				const Pixel in = image.at(at);
				sum = {sum.r + in.r, sum.g + in.g, sum.b + in.b, sum.a + in.a};
			}
			const auto n = float(images.size());
			return Pixel{sum.r / n, sum.g / n, sum.b / n, sum.a / n};
		});
	}
	NumberParam shutter_;
	IntegerParam samples_;
};
OPENGRIP_EFFECT(Trail)
```

## 7. `render`

```cpp
// opengrip/render.hpp
/*! The center of an output pixel, as a position, and its place in the grid of this render. Rows count up. */
struct Place {
	double x{0}, y{0};
	int column{0}, row{0};
};

/*! Pixels in memory. A copy is cheap. Outside its area an image is transparent black. */
class Image {
public:
	bool empty() const;
	Rect area() const;
	Pixel at(const Place& place) const;
	/*! Blended from the four pixels around a position. */
	Pixel sample(Point position) const;
	Pixel average() const;
};

class Frame {
public:
	template <typename Handle> typename Handle::Value value(const Handle& handle) const;
	template <typename T> const T& kept() const;
	Records records(const Analysis& analysis) const;
	double progress() const;
	Time time() const;
	std::int64_t frameIndex() const;
	std::optional<Clip> clip() const;
	Size size() const;
	Point scale() const;
	const EffectId& effectId() const;
	const Host& host() const;
	/*! `forEachPixel` and `run` ask by themselves. */
	bool cancelled() const;

	/*! An image that `prepare` requested. */
	Image image(Input input) const;
	/*! Computes every output pixel, on several threads. */
	Error forEachPixel(const std::function<Pixel(const Place&)>& work) const;
	Error forEachPixel(Input input, const std::function<Pixel(const Pixel&, const Place&)>& work) const;

	Error run(const Kernel& kernel, std::initializer_list<KernelValue> values) const;
	Error run(const Kernel& kernel, const KernelRun& run) const;

	Error copy(Input input) const;
	/*! Draws a picture over an input, with its center at a position. */
	Error over(Input input, const Picture& picture, Point center) const;
	/*! `to` gives the place of each corner of the input, from the lower left, counterclockwise. The corners are those of
	    `Prepare::areaOf`, and `prepare` requests the part of the input that shows. */
	Error place(Input input, const std::array<Point, 4>& to, double opacity = 1) const;
	Error dissolve(Input from, Input to, double amount) const;
};
```

`std::function` stands here for a template, so that a pixel costs no indirect call.

- `run`, `copy`, `over`, `place`, and `dissolve` work on the frame's own device.
- `image` and `forEachPixel` read memory. On a frame that lives on the GPU the adapter copies it to memory and back, except on OpenFX
  (section 18). An effect that uses no kernel gets frames in memory where the host has them.
- `place` samples between pixels. Where the image gets smaller, it averages up to 8 by 8 samples for each pixel, the same on
  the CPU and the GPU.
- An effect with a kernel is offered to a host for the GPU paths that every one of its kernels has a build for.

### Kernels

```cpp
// opengrip/kernel.hpp
/*! A Slang kernel with its builds, as the plug-in's build embeds it. */
class Kernel : public Part {
public:
	explicit Kernel(const EmbeddedKernel& kernel);
};

/*! A value for a key of the kernel's metadata. */
struct KernelValue {
	std::string_view key;
	std::variant<bool, int, double, Point, Point3, RGB, RGBA, std::vector<double>> value;
};

/*! An image that the effect made: a text, a drawing, or a table for a kernel. A copy is cheap. */
class Picture {
public:
	Picture() = default;
	/*! `work` gives each pixel. Rows count up. */
	static Picture make(int columns, int rows, const std::function<Pixel(int column, int row)>& work);
	bool empty() const;
	int columns() const;
	int rows() const;
};

struct TextStyle {
	std::string font{};  /*!< The family. Empty is the system's font. */
	double size{24};   /*!< In pixels of the picture. */
	RGBA color{1, 1, 1, 1};
	bool bold{false}, italic{false};
};
/*! Empty for an empty text, and where the system draws none. */
Picture textPicture(std::string_view text, const TextStyle& style);
/*! The gradient from left to right, 256 columns and one row. */
Picture gradientPicture(const Gradient& gradient);
/*! A table for a kernel: one row for each channel. */
Picture curvesPicture(const Curves& curves, const std::vector<CurveChannel>& channels);

struct KernelRun {
	std::vector<KernelValue> values;
	/*! For the textures without a key, in order. */
	std::vector<Input> sources{kInput};
	/*! For the textures with a key. */
	std::vector<std::pair<std::string_view, Input>> images{};
	std::vector<std::pair<std::string_view, Picture>> pictures{};
};
```

- The kernel contract is D-009. Kernels work with y up and get lengths and positions in the pixels of the render, where the
  metadata says `pixelUnits`.
- A kernel reads and writes the color that `EffectDescriptor::alpha` states.
- A picture holds color times alpha, as every `Pixel` does. A kernel gets it as `EffectDescriptor::alpha` states, so a table of
  numbers keeps its alpha at 1.
- An image that the metadata lists under `placements` has its center at the placement's point, times its scale. A picture keeps its
  pixels there, as `over` draws it. The output's size stays what `prepare` states, also with `drawAreas`.
- A wrong or missing key is a mistake in the code. The null host runs each kernel's keys once and reports it.

### Linear light

```cpp
// opengrip/linear_light.hpp
/*! The effect computes in linear light. Where the host does not name its color space, a menu under this number asks the user. */
class LinearLight : public Part {
public:
	LinearLight(ParameterId menu, std::string key);
};
```

## 8. Changes

A hook that may write gets a `Writer`. No other code can write.

```cpp
// opengrip/changes.hpp
/*! Names an applied effect in this session. A duplicate shares it until the user's first change of the copy. */
using EffectId = std::string;

/*! The parameters outside a render, at the host's current time. */
class Values {
public:
	template <typename Handle> typename Handle::Value value(const Handle& handle) const;
	template <typename Handle> std::vector<Time> keyTimes(const Handle& handle) const;
	Time time() const;
	std::optional<Clip> clip() const;
	Size size() const;
	const EffectId& effectId() const;
	const Host& host() const;
};

class Writer : public Values {
public:
	/*! A menu takes a key. A number is brought into its range. */
	template <typename Handle> Error set(const Handle& handle, const typename Handle::Value& value);
	/*! Replaces every keyframe. Without any, the parameter has none afterwards. */
	template <typename Handle> Error setKeys(const Handle& handle, const std::vector<std::pair<Time, typename Handle::Value>>& keys);
};

/*! What the user did. */
class Change : public Writer {
public:
	template <typename Handle> bool is(const Handle& handle) const;
	/*! Returns before the analysis has ended on some hosts (section 10). */
	Error startAnalysis(const Analysis& analysis, const AnalysisRange& range = {});
	/*! Shows a text after the hook. */
	void message(std::string text);
	/*! Nothing when the user cancels. */
	std::optional<RGB> pickColor(std::string title, RGB start);
	Error movePlayhead(Time time);
};

/*! Changes how parameters look. */
class Panel : public Values {
public:
	template <typename Handle> void show(const Handle& handle, bool on);
	template <typename Handle> void enable(const Handle& handle, bool on);
	template <typename Handle> void rename(const Handle& handle, std::string name);
	/*! Other names for the rows of a menu, and no more rows than it declares. */
	void entries(const ChoiceParam& choice, std::vector<ChoiceEntry> entries);
};

/*! The values of a project from an older schema. */
class Upgrade {
public:
	template <typename Handle> typename Handle::Value value(const Handle& handle) const;
	template <typename Handle> void set(const Handle& handle, const typename Handle::Value& value);
};

enum class Posted {
	Ran,
	Waiting,  /*!< Until the user's next change of the effect. It is lost when the project closes first. */
	Gone,     /*!< The effect no longer exists. A host that does not tell gives `Waiting`. */
};
/*! Runs a change from any thread, for a window or a companion application. */
Posted postChange(const EffectId& effect, std::function<Error(Writer&)> change);
```

- **Undo.** The writes of one hook are one undo step where the host allows it.
- **`postChange` never promises.** FxPlug runs the change at once. After Effects and Premiere Pro take it with the user's
  next change. OpenFX runs it at once only in a host that saves such a write, draws it again, and undoes it. Resolve's
  Edit and Color pages do not (Q-RESOLVE-047), so it waits there. An author must keep a result in a place of its own
  until the function ran.
- **Two threads.** While a change runs, another thread's `postChange` gives `Ran` and returns. That change runs right after the first
  one, so neither thread waits for the other. It is lost if the effect goes away first.
- `Capability::WritesAnyTime` tells the two apart before the call.
- **What a control writes is the user's change.** After each event of a view, an editor, or an overlay, `changed` runs for every
  parameter that the event wrote, and `refresh` follows. What `changed` writes there runs no further `changed`.

## 9. Saved data and objects

| Need | Use | Saved | Follows undo |
| --- | --- | --- | --- |
| A value the user edits | A parameter | Yes | Yes |
| Data the effect works out: a count, a bake, a file's name | `StateEntry` | Yes | On Adobe. Elsewhere it depends on the host |
| A cache, a window, a connection | `PerEffect` | No | No |
| What one render needs | `Prepare::keep` | No | No |

```cpp
// opengrip/state.hpp
/*! A saved entry of an applied effect. It is read and written with `value` and `set`, as a parameter is. */
template <Saved T>
class StateEntry : public Part {
public:
	using Value = T;
	explicit StateEntry(std::string key);
};

/*! One object for each applied effect, made at its first use. */
template <typename T>
class PerEffect : public Part {
public:
	explicit PerEffect(std::function<std::shared_ptr<T>()> make);
	/*! Safe on several threads. `T` guards its own members. */
	std::shared_ptr<T> of(const EffectId& effect) const;
};
```

The framework can drop a `PerEffect` object at any time and make it again. It moves with an effect whose identifier changes.

## 10. Analysis

The author supplies a pass. The host decides when the frames come.

```cpp
// opengrip/analysis.hpp
struct AnalysisRange {
	/*! Without one: the clip's first and last frame. The same time in both measures one frame. */
	std::optional<Time> first{};
	std::optional<Time> last{};
	bool backward{false};
};

struct AnalysisFrame {
	Image image;
	Time time;
	std::int64_t index{0};  /*!< The frame's number in the clip, from 0. */
};

class AnalysisPass {
public:
	virtual ~AnalysisPass() = default;
	/*! Runs on one thread, frame after frame. Bytes in `record` are kept for the frame. */
	virtual Error frame(const AnalysisFrame& frame, Bytes& record) = 0;
	/*! Runs after the last frame. It writes what the whole pass found. */
	virtual Error ended(Writer& writer);
};

class Analysis : public Part {
public:
	/*! `make` reads the parameters as they are at the start. A pass cannot read them later. */
	Analysis(std::string key, std::function<std::unique_ptr<AnalysisPass>(const Values&)> make);
};

/*! The saved records. Empty before an analysis has ended. */
class Records {
public:
	bool empty() const;
	std::optional<Bytes> at(std::int64_t index) const;
	/*! The nearest record at or before a frame. */
	std::optional<Bytes> latest(std::int64_t index) const;
};
```

| Host | When the pass runs | How `ended` writes |
| --- | --- | --- |
| OpenFX, After Effects | Inside the click, with a progress window | At once |
| Final Cut Pro, Motion | After the click, when the host sends the frames | Through `postChange`, which runs at once there |
| Premiere Pro | Not at all. `startAnalysis` gives `Unsupported`, and the capability is off | — |

A pass that fails or is cancelled leaves the old records in place. A measurement of one frame at a click is an analysis
with one frame, because FxPlug lends no pixels during a click.

## 11. Controls

```cpp
// opengrip/controls.hpp
/*! The parameters as a control reaches them. A write is accepted during a pointer or key event. */
class ControlValues : public Values {
public:
	template <typename Handle> Error set(const Handle& handle, const typename Handle::Value& value);
};

class Overlay {
public:
	/*! It lives as long as the parts. */
	ControlValues& values();
	void add(std::unique_ptr<OverlayPart> part);
};
```

- An overlay is a list of parts. A part draws itself, tests a hit, and follows a drag, all in positions of section 3.
- A view draws into an image and gets pointer and key events. It serves a `ViewParam` row and a custom parameter with
  `control`.
- The adapter picks the place: the inspector row in FxPlug, the row in After Effects, and in OpenFX a window behind a button.
- In OpenFX a second click brings the open window to the front. Hiding or disabling the parameter closes it, and so does the
  end of the effect. The stated size is the smallest one, and the window grows up to three times as large.
- From a press to its release, the writes are one undo step where the host allows it. A view is drawn again after its own
  writes, after a change elsewhere, and when the host reports a new time. A drag is not interrupted.
- The null host reports a parameter with `control`, and a `ViewParam`, for which `Effect::control` makes no view.

## 12. Tools

OpenGrip has no curve, path, or overlay engine of its own. One header names the types of the host library that is built
against:

```cpp
// opengrip/tools.hpp
// Values of parameters
using Path = tools::PathData;
using Curves = tools::CurveSet;
using CurveChannel = tools::CurveChannel;
using Gradient = tools::GradientData;
using Levels = tools::HistogramLevels;
// Parts over the image
using OverlayPart = tools::OverlayPart;
using AngleDialPart = tools::AngleDialPart;
using OverlayGeometry = tools::OverlayGeometry;
using OverlayModifiers = tools::OverlayModifiers;
// Views, and drawing for both
using View = tools::ViewContent;
using ViewMouse = tools::ViewMouse;
using ViewMenuItem = tools::ViewMenuItem;
using DrawKit = tools::DrawKit;
using DrawColor = tools::OverlayColor;
using DrawColorRole = tools::OverlayColorRole;
using DrawTextAlign = tools::OverlayTextAlign;
/*! The point in the functions of a part and a view. It converts to and from `Point`. */
using CanvasPoint = tools::Point2D;
```

- **The list is closed.** An effect uses these names and no others. `tools` is not open to effects, or every function of a host library
  would be part of this API. A name joins the list with the first example that needs it.
- Text, gradient tables, and curve tables are pictures of section 7, so an effect needs no image type of a library.
- OfxGrip and AEGrip have all these types under the same names. FxGrip's adapters carry copies.
- **A tool may move to GripTruck or stay in the host libraries.** Both work: only this header changes, and effects do not.
- **The risk:** the copies may drift while each library becomes more specific. The comparison between hosts will compile and render
  every example against each library, so a difference shows there first.

**One byte form.** A project stays in its host, but a preset goes from host to host. Each value therefore has one form in a preset, on
FxPlug too. The names are those of GripTruck's `Formats.md`.

| Value | Form |
| --- | --- |
| Path | `OGPD` |
| Curves | `OGCS` |
| Gradient | `OGGR` |
| Levels | `OGHL` |
| Custom | `GFLT`, with `kVersion` as the version of the type |

## 13. The host, identity, and the build

```cpp
// opengrip/host.hpp
enum class Capability {
	HostTransition,       /*!< The host drives the progress and supplies the second image. */
	Keyframes,            /*!< `setKeys` */
	WritesAnyTime,        /*!< `postChange` runs at once. */
	AnalysisFrames,       /*!< `startAnalysis` */
	AnalysisOtherImages,  /*!< An analysis can read a second image. */
	DisabledState,        /*!< `Panel::enable` */
	ChangedEntries,       /*!< `Panel::entries` */
	PlayheadMoves,        /*!< `Change::movePlayhead` */
	RowViews,             /*!< A view shows among the controls. Elsewhere it has a window. */
	Overlays,
	HostScene,            /*!< The host has a camera and lights. */
	Planes,               /*!< Images beside the color, such as motion. */
	TimelineTimecode,
	ObjectTracking,
};

class Host {
public:
	/*! For a text or a log. Code asks for a capability. */
	std::string name() const;
	std::string version() const;
	bool has(Capability capability) const;
	/*! What only one host has, or null: `host.extension<opengrip::ofx::Resolve>()`. */
	template <typename E> const E* extension() const;
};
```

| Without the capability | What happens |
| --- | --- |
| `HostTransition` | A filter with an image parameter "Next Image" and a slider "Transition Completion" |
| `Keyframes` | `setKeys` writes the value at the current time and returns `none` |
| `WritesAnyTime` | `postChange` waits |
| `AnalysisFrames`, `AnalysisOtherImages`, `PlayheadMoves` | The call gives `Unsupported` |
| `DisabledState`, `ChangedEntries` | The call does nothing |
| `RowViews` | A window behind a button |
| `Overlays` | The parameters' own controls remain |
| `HostScene` | The effect's own camera and lights |
| `Planes` | An image parameter that holds the vectors |
| `TimelineTimecode` | The clip's own time |
| `ObjectTracking` | The part that tracks gives `Unsupported` |

The build writes a report with these rows for each effect and host.

**The product.** The build needs the identifiers before any code runs in a host, so the product stands in CMake:

```cmake
opengrip_add_product(Examples
	IDENTIFIER   org.example.effects
	ADOBE_PREFIX EXMP
	HOSTS        OFX AE FXPLUG
	EFFECTS      Wipe.cpp Brightness.cpp
	KERNELS      EqualizeKernel.slang)
```

| Identifier | Default |
| --- | --- |
| OpenFX | `<identifier>.<key>` |
| FxPlug | A version 5 UUID of the OpenFX default, in a namespace UUID that OpenGrip fixes once |
| Adobe | `<prefix> <key>`. The build fails above 31 bytes and asks for `ids.adobe` |

OpenFX and FxPlug get one bundle or app with all effects, and Adobe gets one bundle for each effect. One host is built at a
time.

`OPENGRIP_EFFECT(Class)` makes a class a plug-in, once for each file and at global scope.

## 14. Threads and errors

- `setup` and `declare` run alone. `upgrade`, `prepare`, and `render` run on any thread, several at once, also for one applied
  effect.
- `changed`, `refresh`, `overlay`, and `control` run one at a time, on the main thread. An OpenFX host decides its own thread for them.
- `keepLater`'s function, `PerEffect::of`, and the posted function count as the hook they run in.
- No lock of the author's is held across a call of a hook object. A host can wait for a render inside such a call.
- A hook that returns an error ends its action. The host shows the message where it has a place for it, and the log always
  has it. `Cancelled` is never shown.
- A read of a parameter the host cannot give returns the default and logs it once.

## 15. How the hosts serve it

### OpenFX, through OfxGrip's native layer (built first)

Built and tested against OfxGrip `107262b`.

The tests compare the frames of each device with those from memory. The largest differences on 2026-12-29, where 1 is white:

| Machine | Device | Largest difference |
| --- | --- | --- |
| Windows 10, GeForce RTX 5070 Ti, driver 595.71 | CUDA | 0.0000022 |
| Windows 10, GeForce RTX 5070 Ti, driver 595.71 | OpenCL | 0.0000024 |
| macOS, Apple silicon | Metal | 0.0000030 |
| macOS, Apple silicon | OpenCL | 0.0000022 |

These are renders in OfxGrip's mini host. On Windows, OpenGrip has not run in a real host yet.

| OpenGrip | OfxGrip |
| --- | --- |
| The one effect object | A member of the bundle. One `ImageEffect` for each instance points at it |
| `setup`, `declare` | `describe`, `describeInContext` |
| Filter | The Filter and General contexts |
| Generator | The Generator and General contexts |
| Transition | The Transition context, where `progress()` is the host's `Transition` parameter. The Filter and General contexts get the slider and an optional clip |
| Key | The parameter's OpenFX name. An image parameter is an optional clip of that name |
| Number | `ParamBuilder::id` |
| Menu | `addChoice`, saved by index |
| Point | `Double2D` in canonical coordinates. The adapter moves the origin to the lower left corner of `Source` |
| Curves, levels, gradient, custom | A custom parameter with the encoded value, hidden, and a button `opengrip_edit_<key>` that opens its editor or view. Resolve does not animate one |
| A `ViewParam` | A button under its own key, which opens the window |
| `StateEntry`, records | `ofxgrip_state`, under `opengrip.<key>` |
| `prepare` | Asked by `regionOfDefinition`, `regionsOfInterest`, `framesNeeded`, and `identity`, and at the start of `render` |
| `passThrough` | `identity`, with the time of the request |
| `keepLater` | Runs at the start of `render` |
| `variesOverTime` | `EffectDescriptor::frameVarying` |
| `render` | `render`, declared `FullySafe`, with tiles |
| GPU paths | `metalRender`, `cudaRender`, `openCLRender`, from the kernels' builds |
| `changed`, `refresh` | `changed`. `refresh` also runs in `created` |
| `setKeys` | `ParamSet::setKeys` |
| `startAnalysis` | The `Analysis` component, inside the action |
| `overlay` | `createOverlay` |
| `upgrade` | Values replaced in the snapshot, and written in `created` |
| `ids.openfxMajor` | `EffectRegistration::major`. The version makes the minor number |

### FxPlug and Adobe

| OpenGrip | FxGrip | AEGrip |
| --- | --- | --- |
| `prepare` | In the plug-in state, for the tile requests, and in both rectangle calls. What it read from the host travels in the state, so a later run reads the same values | `preRender` |
| `passThrough` | A copy | A copy |
| `keep` | Made again from the state in the render | Pre-render data |
| A 3D point | A point and a slider | Native in After Effects, a point and a slider in Premiere Pro |
| `StateEntry` | FxGrip's parameter data | `kInstanceState` |
| `size()` before the first render | FxPlug does not tell it. The adapter runs `prepare` again when it does | Known |
| `postChange` | At once | With the next change |

Steps 4 and 5 check these two columns against the libraries' settled APIs.

## 16. What the examples need

The API was compared with the calls and hooks that the 54 examples use in their AEGrip form (AEGrip-Examples `5a51802`).

The declarations and the examples of this document compile. So do six sketches that cover the most demanding effects: Follow,
HistoGrid, Supervisor with the saved data of PathMaster and the upgrade of Product, Title, Grade with the parameter types of
Paramarama, and Remote. Both ran through the compiler against the tool headers of OfxGrip `e73894a` and AEGrip `0ad30d1`.
This shows that the names and types fit together. It does not show a picture. Follow's sketch measures without the object
tracker, which comes later. Only Apple's compiler has read the code.

| Part | Examples that need it beyond parameters and pixels |
| --- | --- |
| A kernel of their own | 18 effects, among them Vignette, Grade, and Fx3DBox |
| Requests at other times | FxTemporalBlur, TemporalBlur, Trail, RandomFrameAccess, Speed, Checkout |
| Second images | Checkout, Transformer, FxPictureInPicture, FxTimeCodeImageWell |
| A transition | Wipe, DissolveTransition |
| An output area or a request of its own size | Resizer, FxSimpleScale, FxShape, Move, Shifter, HistoGrid, and the generators |
| Analysis | FxBrightnessAnalysis, Follow, HistoGrid |
| Overlays | CircleUI, FxShape, Move, Follow, Gain, and Cutout where the host draws no mask |
| Views of their own in rows | ColorBox, ColorGrid, HistoGrid, FxSimpleColorCorrector |
| Keyframes | Title, FxDynamicBrightness, and Grade's presets |
| `refresh` | Supervisor, Trail, Gain, FxGradientCheckerboard |
| `upgrade` | Product |
| Saved data | PathMaster |

**In one host only.** Four After Effects samples show something that no other host has. Each becomes a host extension (section 13)
or takes another form:

| Example | What | In OpenGrip |
| --- | --- | --- |
| Checkout | The Options button of the panel | A button parameter |
| Convolutrix | The list of files and fonts a project needs | An extension of the Adobe adapter |
| Shifter | A message from another plug-in | The same |
| SmartyPants | A flag that follows a parameter, and the composition's background | The same |

**Features that come later.** The effect uses each as a `Part`, so the hooks above do not change. Their own interfaces are
written with the examples that need them, in step 7.

| Feature | Examples |
| --- | --- |
| 3D space, particles | Fx3DBox, Snow, Bounce, Resizer |
| Saved simulation | Bounce |
| Inference and generated clips | Soft Focus, Clouds, Light Leak |
| Object tracker | Follow |
| Licensing, About menu, debug menu | Product |
| Presets and their browser. AEGrip drops a preset's category, thumbnail, and preview today, and only FxGrip writes a toggle as a Boolean | Grade |
| Companion channel | Remote |
| Translated texts | FxSimpleColorCorrector |
| Mask and mix, channel menu, shutter | Exposure, Trail |
| Retimer | Speed |

## 17. What changed since the trial

| Trial | Now | Why |
| --- | --- | --- |
| A group takes two numbers | One | The rule of section 5 gives the second |
| `frame.at(kInput, place)` | `frame.image(kInput).at(place)`, and `forEachPixel(kInput, …)` | No search for the image at each pixel, and a visible point where a GPU frame is copied to memory |
| `Place::line` counts down | `Place::row` counts up | One direction of y everywhere |
| A text image of the host library | `Picture` and `textPicture` | No image type of a library in the API |
| `effect.kernels`, `effect.analysis` | `effect.uses(part)` | One way to add a part, and the GPU paths follow from the builds |
| `prepare` makes the text image | `keepLater` | The native OpenFX adapter asks `prepare` up to four times for a frame |
| `post`, without an answer | `postChange`, which says what happened | A companion can tell its user |
| The pass sees frames only | It also reads the start values and writes in `ended` | Follow and HistoGrid write what they found. Motion refuses reads while it sends frames |
| `setKeys` takes fractions of the clip | It takes times, and `Clip::at` gives them from a fraction | Keys at any time |
| — | `refresh`, `upgrade`, `control`, `passThrough`, `StateEntry`, `PerEffect`, `LinearLight` | The examples of section 16 |

The plan's section 4 follows this document.

## 18. Open points

**Settled in a real host during step 3 or later:**

| Question | Where |
| --- | --- |
| Where time 0 and the lower left corner lie for a trimmed clip, and for one smaller than the timeline | Final Cut Pro in step 4 |
| Whether a change after the click works in FxPlug hosts as in the mini host | Final Cut Pro and Motion in step 4 |
| Overlays and views in Premiere Pro | AEGrip's live phase |
| Whether a host keeps a menu's position past the last entry when it saves the project. Final Cut Pro keeps it over a restart (Q-FCP-017), and Resolve's Fusion page turns a script's position past the end into the last entry | Resolve with two versions of an effect, Motion in step 4, AEGrip's live phase |
| Adobe's straight color, row order, and rounding | AEGrip's live phase |

**What Resolve 21.1.1 on the Mac showed:**

- On the Edit page, time 0 is the first frame of the media, also when the clip is trimmed. `clip()` is the length of the media.
  An effect that writes a fade over the clip therefore writes it over the untrimmed length.
- On the Edit page, the image is the whole timeline frame, also for a smaller clip. On the Fusion page it is the input's own size.
- A point's default is a fraction of the project, because the host places it. On a smaller image of the Fusion page, the middle of the
  project is not the middle of the image.
- The Edit and Fusion pages ask `prepare` about two to five times for each rendered frame. `keepLater` makes its object only for the
  render, so no cache is needed.
- On the Fusion page, the question what a clip covers never returns while a script changes a locked composition. Hooks outside a
  render there take the area of the last render, and before the first render the project's.
- `postChange` runs at once on the Fusion page, and with the user's next change on the Edit page.
- On the Fusion page, the picture, the controls, and a button's name follow a drag in a window as it goes. One undo takes back the
  whole drag, and the open window shows it.
- A generator's frame on the Edit page has 32-bit float colors. Values up to 50 come back when the clip is darkened (Q-RESOLVE-065).
- An error that `changed` returns shows its own text in a window on the Edit page (Q-RESOLVE-066).
- Values from the windows are the same after the project is saved and opened again, on both pages, and after a restart on the Edit
  page. An open window closes with its project, and Resolve quits with one open.

**Gaps of the OpenFX adapter:**

- On a frame that lives on the GPU, `image` gives an empty image with a line in the log, and `forEachPixel` ends with an error.
  OfxGrip offers no copy to memory, because OpenFX asks a GPU render to return without waiting for the queue, and a copy has to
  wait. This stays so. It only concerns an effect that also has a kernel, because every other effect gets its frames in memory. An
  effect that reads pixels in every host has no kernel.
- `Prepare::dependsOn` does nothing, because an OpenFX host has no way to take such a statement.
- On Resolve's Edit page a change from a window has no undo step, and the picture and the other controls follow at the next frame
  change (Q-RESOLVE-047).
- On the Edit page, Resolve keeps a removed effect for its undo, so the effect's window stays open. OpenFX does not tell the effect.
  After an undo the window edits the restored effect.
- On the Mac, every window opens at the middle of the host's window, so a second one covers the first. OfxGrip places them.
- Linux has no window. The button then shows a message.
- The editor of curves has an undo history of its own, with ⌘Z. Those of gradients and levels have none. The levels editor shows no
  histogram of the image.

**Left out for now:**

- Numbers above 4900 and extra numbers stated by hand, for a product that moves from FxGrip or AEGrip. Its effects can stay on
  their library until then.
- Hooks for an effect that is applied or removed. `Part` can offer them to a feature without a change of `Effect`.
- The positions of other clips with the same effect, which FxSimpleColorCorrector reads in After Effects. It is a host
  extension.
- Raw access to a frame on the GPU, which section 4 of the plan names. No example needs it. Its output is a texture on one host and a
  buffer on another, so it first needs a stated size, row step, channel order, row direction, and alpha.
- The raw memory of an image, for a tool that reads a whole image. It comes with the object tracker, and promises 32-bit float in the
  order RGBA with the effect's alpha, row 0 at the bottom, and a row step that can be negative. The adapter converts another layout.
- The C interface. The hooks take handles, plain values, and callbacks, so each has a form in C. `keep` becomes a pointer
  with a function that frees it, and `Saved` becomes two functions. It is written in step 8.
