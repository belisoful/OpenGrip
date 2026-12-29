// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  values.hpp
	@brief Positions, colors, times, errors, and the bytes of saved data.

	Section 3 of `Docs/API.md` has the conventions.
*/
#pragma once

#include <compare>
#include <concepts>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace opengrip {
inline namespace v0 {

using Bytes = std::vector<std::uint8_t>;

namespace detail {

template <typename T>
concept HasXY = requires(T v) { requires std::same_as<decltype(v.x), double>; requires std::same_as<decltype(v.y), double>; };
template <typename T>
concept HasRGB = requires(T v) { requires std::same_as<decltype(v.r), double>; requires std::same_as<decltype(v.g), double>; requires std::same_as<decltype(v.b), double>; };
template <typename T>
concept HasEdges = requires(T v) { requires std::same_as<decltype(v.x1), double>; requires std::same_as<decltype(v.y1), double>; requires std::same_as<decltype(v.x2), double>; requires std::same_as<decltype(v.y2), double>; };
template <typename T>
concept HasZ = requires(T v) { v.z; };
template <typename T>
concept HasAlpha = requires(T v) { v.a; };

/*! A plain structure of a tool. */
template <typename T>
concept LikePoint = std::is_aggregate_v<T> && HasXY<T> && !HasZ<T>;
template <typename T>
concept LikePoint3 = std::is_aggregate_v<T> && HasXY<T> && HasZ<T>;
template <typename T>
concept LikeRGB = std::is_aggregate_v<T> && HasRGB<T> && !HasAlpha<T>;
template <typename T>
concept LikeRGBA = std::is_aggregate_v<T> && HasRGB<T> && HasAlpha<T>;
template <typename T>
concept LikeRect = std::is_aggregate_v<T> && HasEdges<T>;

}  // namespace detail

/*! `Point`, `Point3`, `Rect`, `RGB`, and `RGBA` convert to and from any plain structure with just their
    members, such as a tool's point. */
struct Point {
	double x{0}, y{0};
	constexpr Point() = default;
	constexpr Point(double xIn, double yIn) : x(xIn), y(yIn) {}
	template <detail::LikePoint T>
	constexpr Point(const T& other) : x(other.x), y(other.y) {}  // NOLINT(google-explicit-constructor)
	template <detail::LikePoint T>
	constexpr operator T() const { return T{x, y}; }  // NOLINT(google-explicit-constructor)
	friend constexpr bool operator==(const Point&, const Point&) = default;
};

struct Point3 {
	double x{0}, y{0}, z{0};
	constexpr Point3() = default;
	constexpr Point3(double xIn, double yIn, double zIn) : x(xIn), y(yIn), z(zIn) {}
	template <detail::LikePoint3 T>
	constexpr Point3(const T& other) : x(other.x), y(other.y), z(other.z) {}  // NOLINT(google-explicit-constructor)
	template <detail::LikePoint3 T>
	constexpr operator T() const { return T{x, y, z}; }  // NOLINT(google-explicit-constructor)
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
	constexpr Rect(double x1In, double y1In, double x2In, double y2In) : x1(x1In), y1(y1In), x2(x2In), y2(y2In) {}
	template <detail::LikeRect T>
	constexpr Rect(const T& other) : x1(other.x1), y1(other.y1), x2(other.x2), y2(other.y2) {}  // NOLINT(google-explicit-constructor)
	template <detail::LikeRect T>
	constexpr operator T() const { return T{x1, y1, x2, y2}; }  // NOLINT(google-explicit-constructor)
	/*! 0 when the edges are the wrong way round, as for `height`. */
	constexpr double width() const { return x2 > x1 ? x2 - x1 : 0; }
	constexpr double height() const { return y2 > y1 ? y2 - y1 : 0; }
	constexpr bool empty() const { return !(x2 > x1 && y2 > y1); }
	/*! An empty one stays empty. */
	constexpr Rect grown(double by) const { return empty() ? Rect{} : Rect{x1 - by, y1 - by, x2 + by, y2 + by}; }
	/*! `Rect{}` when the two do not meet. */
	constexpr Rect intersect(const Rect& other) const
	{
		const Rect both{x1 > other.x1 ? x1 : other.x1, y1 > other.y1 ? y1 : other.y1, x2 < other.x2 ? x2 : other.x2, y2 < other.y2 ? y2 : other.y2};
		return both.empty() ? Rect{} : both;
	}
	/*! An empty one counts for nothing. */
	constexpr Rect unite(const Rect& other) const
	{
		if (empty() || other.empty()) {
			return empty() ? (other.empty() ? Rect{} : other) : *this;
		}
		return {x1 < other.x1 ? x1 : other.x1, y1 < other.y1 ? y1 : other.y1, x2 > other.x2 ? x2 : other.x2, y2 > other.y2 ? y2 : other.y2};
	}
	friend constexpr bool operator==(const Rect&, const Rect&) = default;
};

/*! Straight colors. */
struct RGB {
	double r{0}, g{0}, b{0};
	constexpr RGB() = default;
	constexpr RGB(double rIn, double gIn, double bIn) : r(rIn), g(gIn), b(bIn) {}
	template <detail::LikeRGB T>
	constexpr RGB(const T& other) : r(other.r), g(other.g), b(other.b) {}  // NOLINT(google-explicit-constructor)
	template <detail::LikeRGB T>
	constexpr operator T() const { return T{r, g, b}; }  // NOLINT(google-explicit-constructor)
	friend constexpr bool operator==(const RGB&, const RGB&) = default;
};

struct RGBA {
	double r{0}, g{0}, b{0}, a{1};
	constexpr RGBA() = default;
	constexpr RGBA(double rIn, double gIn, double bIn, double aIn = 1) : r(rIn), g(gIn), b(bIn), a(aIn) {}
	template <detail::LikeRGBA T>
	constexpr RGBA(const T& other) : r(other.r), g(other.g), b(other.b), a(other.a) {}  // NOLINT(google-explicit-constructor)
	template <detail::LikeRGBA T>
	constexpr operator T() const { return T{r, g, b, a}; }  // NOLINT(google-explicit-constructor)
	friend constexpr bool operator==(const RGBA&, const RGBA&) = default;
};

/*! A color in a render. It never converts from or to an `RGBA`, which is straight. */
struct Pixel {
	float r{0}, g{0}, b{0}, a{0};
	friend constexpr bool operator==(const Pixel&, const Pixel&) = default;
};
Pixel mix(const Pixel& from, const Pixel& to, double amount);

namespace detail {

/*! Writes a line for the author, once for each text. */
void logOnce(const std::string& text);
/*! Replaces where the lines go. Null brings back the standard error. */
void setLog(std::function<void(const std::string&)> log);

}  // namespace detail

// ---- time ---------------------------------------------------------------------------------------------

/*! Frames in a second. Both numbers are above 0. */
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
	/*! A place between two frames stays there, to a thousandth of a frame. */
	static Time ofFrames(double frames, Rate rate);
	double seconds() const;
	/*! The exact place. */
	double frames(Rate rate) const;
	/*! The number of the frame. Saved data may use it.
	    @discussion From a scale of 600 up it adds half a tick, because such a scale is a host's own clock
	    and the host rounded the frame's time to its nearest tick. The rule never changes. */
	std::int64_t frameIndex(Rate rate) const;
	/*! Exact and reduced where the scale fits. Otherwise the result is rounded to the finer scale. */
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

// ---- errors -------------------------------------------------------------------------------------------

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

namespace detail {

template <typename T>
concept ToolError = requires(const T& e) {
	{ e.message() } -> std::convertible_to<std::string>;
	{ e.developerMessage() } -> std::convertible_to<std::string>;
	{ e.code() == decltype(e.code())::Codec } -> std::same_as<bool>;
};

template <typename Code>
constexpr ErrorCode errorCodeOf(Code code)
{
	switch (code) {
	case Code::None: return ErrorCode::None;
	case Code::Cancelled: return ErrorCode::Cancelled;
	case Code::Unsupported:
	case Code::Format: return ErrorCode::Unsupported;
	case Code::Value:
	case Code::InvalidParameter: return ErrorCode::InvalidValue;
	case Code::Codec: return ErrorCode::UnreadableData;
	case Code::NotFound: return ErrorCode::NotFound;
	case Code::WrongPhase: return ErrorCode::WrongHook;
	case Code::Memory: return ErrorCode::Memory;
	default: return ErrorCode::Failed;
	}
}

}  // namespace detail

class [[nodiscard]] Error {
public:
	static Error none() { return {}; }
	static Error make(ErrorCode code, std::string message, std::string detail = {}) { return {code, std::move(message), std::move(detail)}; }
	/*! From an error of the host library, so that a hook can return one. */
	template <detail::ToolError T>
	Error(const T& error) : Error(detail::errorCodeOf(error.code()), error.message(), error.developerMessage()) {}  // NOLINT(google-explicit-constructor)
	bool ok() const { return code_ == ErrorCode::None; }
	/*! True for an error. */
	explicit operator bool() const { return !ok(); }
	ErrorCode code() const { return code_; }
	/*! For the user. */
	const std::string& message() const { return message_; }
	/*! For the log. */
	const std::string& detail() const { return detail_; }

private:
	Error() = default;
	Error(ErrorCode code, std::string message, std::string detail) : code_(code), message_(std::move(message)), detail_(std::move(detail)) {}
	ErrorCode code_{ErrorCode::None};
	std::string message_;
	std::string detail_;
};

// ---- bytes --------------------------------------------------------------------------------------------

/*! Little-endian, in the notation of GripTruck's `Formats.md`. */
class ByteWriter {
public:
	explicit ByteWriter(Bytes& out) : out_(out) {}
	void u8(std::uint8_t v) { out_.push_back(v); }
	void u16(std::uint16_t v) { number(v, 2); }
	void u32(std::uint32_t v) { number(v, 4); }
	void i32(std::int32_t v) { number(static_cast<std::uint32_t>(v), 4); }
	/*! 64 bits, low half first. */
	void u64(std::uint64_t v) { number(v, 8); }
	void i64(std::int64_t v) { number(static_cast<std::uint64_t>(v), 8); }
	void f32(float v);
	void f64(double v);
	/*! The length in 32 bits, then the data. */
	void text(std::string_view v);
	void bytes(std::span<const std::uint8_t> v);

private:
	void number(std::uint64_t v, int count);
	Bytes& out_;
};

/*! A read without enough data answers false and leaves its argument alone. Every read after it fails too. */
class ByteReader {
public:
	explicit ByteReader(std::span<const std::uint8_t> in) : in_(in) {}
	bool u8(std::uint8_t& v) { return number(v, 1); }
	bool u16(std::uint16_t& v) { return number(v, 2); }
	bool u32(std::uint32_t& v) { return number(v, 4); }
	bool i32(std::int32_t& v) { return number(v, 4); }
	bool u64(std::uint64_t& v) { return number(v, 8); }
	bool i64(std::int64_t& v) { return number(v, 8); }
	bool f32(float& v);
	bool f64(double& v);
	bool text(std::string& v);
	bool bytes(Bytes& v);
	/*! Everything was read, and no read failed. */
	bool done() const { return !failed_ && in_.empty(); }

private:
	bool take(std::size_t count, std::span<const std::uint8_t>& part);
	/*! The data behind a length. A length past the end takes nothing. */
	bool counted(std::span<const std::uint8_t>& part);
	template <typename T>
	bool number(T& v, std::size_t count)
	{
		std::span<const std::uint8_t> part;
		if (!take(count, part)) {
			return false;
		}
		std::uint64_t all = 0;
		for (std::size_t i = 0; i < count; ++i) {
			all |= std::uint64_t{part[i]} << (8 * i);
		}
		v = static_cast<T>(all);
		return true;
	}
	std::span<const std::uint8_t> in_;
	bool failed_{false};
};

}  // namespace v0
}  // namespace opengrip
