// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include <opengrip/values.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <mutex>
#include <numeric>
#include <set>

namespace opengrip {
inline namespace v0 {

namespace detail {

namespace {

struct Log {
	std::mutex mutex;
	std::function<void(const std::string&)> write;
	std::set<std::string> seen;
	static Log& shared()
	{
		static Log log;
		return log;
	}
};

}  // namespace

void setLog(std::function<void(const std::string&)> log)
{
	const std::lock_guard lock(Log::shared().mutex);
	Log::shared().write = std::move(log);
	Log::shared().seen.clear();
}

void logOnce(const std::string& text)
{
	Log& log = Log::shared();
	std::function<void(const std::string&)> write;
	{
		const std::lock_guard lock(log.mutex);
		if (!log.seen.insert(text).second) {
			return;
		}
		write = log.write;
	}
	if (write) {
		write(text);
	} else {
		std::cerr << "OpenGrip: " << text << '\n';
	}
}

}  // namespace detail

namespace {

using Limits = std::numeric_limits<std::int64_t>;
constexpr std::int64_t kMaxScale = std::numeric_limits<std::int32_t>::max();
/*! The smallest scale that counts as a host's own clock. */
constexpr std::int32_t kSmallestRoundedScale = 600;

/*! Floor division by a positive number. */
constexpr std::int64_t floorDiv(std::int64_t a, std::int64_t b)
{
	return a / b - (a % b < 0 ? 1 : 0);
}

constexpr std::int64_t addClamped(std::int64_t a, std::int64_t b)
{
	if (b > 0 ? a > Limits::max() - b : a < Limits::min() - b) {
		return b > 0 ? Limits::max() : Limits::min();
	}
	return a + b;
}

/*! `b` is positive. */
constexpr std::int64_t multiplyClamped(std::int64_t a, std::int64_t b)
{
	if (a > Limits::max() / b) {
		return Limits::max();
	}
	return a < Limits::min() / b ? Limits::min() : a * b;
}

/*! A scale or a rate of 0 or below is a mistake and counts as 1. */
std::int64_t positive(std::int32_t v)
{
	if (v <= 0) {
		detail::logOnce("A time has a scale, or a rate has a number, of " + std::to_string(v) + ". It counts as 1.");
		return 1;
	}
	return v;
}

/*! A time as whole seconds and the ticks after them, so that no product needs more than 64 bits. */
struct Parts {
	std::int64_t seconds;
	std::int64_t ticks;  /*!< From 0 up to the scale. */
	std::int64_t scale;
	explicit Parts(Time t) : seconds(floorDiv(t.value, positive(t.scale))), ticks(t.value - seconds * positive(t.scale)), scale(positive(t.scale)) {}
};

}  // namespace

Pixel mix(const Pixel& from, const Pixel& to, double amount)
{
	const auto part = [amount](float a, float b) { return static_cast<float>(a + (static_cast<double>(b) - a) * amount); };
	return {part(from.r, to.r), part(from.g, to.g), part(from.b, to.b), part(from.a, to.a)};
}

double Rate::value() const
{
	return static_cast<double>(positive(numerator)) / static_cast<double>(positive(denominator));
}

bool operator==(Rate a, Rate b)
{
	return positive(a.numerator) * positive(b.denominator) == positive(b.numerator) * positive(a.denominator);
}

Time Time::ofFrame(std::int64_t frame, Rate rate)
{
	return {multiplyClamped(frame, positive(rate.denominator)), static_cast<std::int32_t>(positive(rate.numerator))};
}

Time Time::ofFrames(double frames, Rate rate)
{
	const std::int64_t numerator = positive(rate.numerator);
	const std::int64_t parts = std::min<std::int64_t>(1000, kMaxScale / numerator);
	const double ticks = std::round(frames * static_cast<double>(parts));
	// 2^53 ticks keep every whole number, and no clip is that long.
	constexpr double kFar = 9007199254740992.0;
	const auto whole = std::isfinite(ticks) ? static_cast<std::int64_t>(std::clamp(ticks, -kFar, kFar)) : 0;
	return {multiplyClamped(whole, positive(rate.denominator)), static_cast<std::int32_t>(numerator * parts)};
}

double Time::seconds() const
{
	const Parts p(*this);
	return static_cast<double>(p.seconds) + static_cast<double>(p.ticks) / static_cast<double>(p.scale);
}

double Time::frames(Rate rate) const
{
	return static_cast<double>(value) * static_cast<double>(positive(rate.numerator)) / (static_cast<double>(positive(scale)) * static_cast<double>(positive(rate.denominator)));
}

std::int64_t Time::frameIndex(Rate rate) const
{
	const Parts p(*this);
	const std::int64_t numerator = positive(rate.numerator);
	const std::int64_t denominator = positive(rate.denominator);
	const std::int64_t whole = multiplyClamped(p.seconds, numerator);
	const std::int64_t frames = floorDiv(whole, denominator);
	const std::int64_t rest = whole - frames * denominator;
	const std::int64_t halfTicks = 2 * p.ticks + (scale >= kSmallestRoundedScale ? 1 : 0);
	return addClamped(frames, (rest + halfTicks * numerator / (2 * p.scale)) / denominator);
}

Time operator+(Time a, Time b)
{
	const Parts p(a);
	const Parts q(b);
	const std::int64_t common = p.scale / std::gcd(p.scale, q.scale) * q.scale;
	const std::int64_t ticks = p.ticks * (common / p.scale) + q.ticks * (common / q.scale);
	const std::int64_t divisor = std::gcd(ticks, common);
	std::int64_t rest = ticks / divisor;
	std::int64_t scale = common / divisor;
	if (scale > kMaxScale) {
		scale = std::max(p.scale, q.scale);
		const std::int64_t step = common / scale;
		rest = ticks / step + (ticks % step * 2 >= step ? 1 : 0);
	}
	return {addClamped(multiplyClamped(addClamped(p.seconds, q.seconds), scale), rest), static_cast<std::int32_t>(scale)};
}

Time operator-(Time a, Time b)
{
	b.value = b.value == Limits::min() ? Limits::max() : -b.value;
	return a + b;
}

std::weak_ordering operator<=>(Time a, Time b)
{
	const Parts p(a);
	const Parts q(b);
	return p.seconds != q.seconds ? p.seconds <=> q.seconds : p.ticks * q.scale <=> q.ticks * p.scale;
}

bool operator==(Time a, Time b)
{
	return (a <=> b) == 0;
}

Time Clip::at(double place) const
{
	return Time::ofFrames((std::round(duration.frames(rate)) - 1) * place, rate);
}

void ByteWriter::number(std::uint64_t v, int count)
{
	for (int i = 0; i < count; ++i) {
		out_.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
	}
}

void ByteWriter::f32(float v)
{
	u32(std::bit_cast<std::uint32_t>(v));
}

void ByteWriter::f64(double v)
{
	u64(std::bit_cast<std::uint64_t>(v));
}

void ByteWriter::text(std::string_view v)
{
	bytes({reinterpret_cast<const std::uint8_t*>(v.data()), v.size()});
}

void ByteWriter::bytes(std::span<const std::uint8_t> v)
{
	u32(static_cast<std::uint32_t>(v.size()));
	out_.insert(out_.end(), v.begin(), v.end());
}

bool ByteReader::take(std::size_t count, std::span<const std::uint8_t>& part)
{
	if (failed_ || count > in_.size()) {
		failed_ = true;
		return false;
	}
	part = in_.first(count);
	in_ = in_.subspan(count);
	return true;
}

bool ByteReader::counted(std::span<const std::uint8_t>& part)
{
	std::uint32_t count = 0;
	return u32(count) && take(count, part);
}

bool ByteReader::f32(float& v)
{
	std::uint32_t bits = 0;
	if (!u32(bits)) {
		return false;
	}
	v = std::bit_cast<float>(bits);
	return true;
}

bool ByteReader::f64(double& v)
{
	std::uint64_t bits = 0;
	if (!u64(bits)) {
		return false;
	}
	v = std::bit_cast<double>(bits);
	return true;
}

bool ByteReader::text(std::string& v)
{
	std::span<const std::uint8_t> part;
	if (!counted(part)) {
		return false;
	}
	v.assign(part.begin(), part.end());
	return true;
}

bool ByteReader::bytes(Bytes& v)
{
	std::span<const std::uint8_t> part;
	if (!counted(part)) {
		return false;
	}
	v.assign(part.begin(), part.end());
	return true;
}

}  // namespace v0
}  // namespace opengrip
