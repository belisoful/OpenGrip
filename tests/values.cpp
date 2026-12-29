// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "Check.hpp"

#include <opengrip/values.hpp>

#include <cmath>
#include <limits>

using namespace opengrip;

namespace {

constexpr Rate kRates[] = {{24000, 1001}, {24, 1}, {25, 1}, {30000, 1001}, {30, 1}, {50, 1}, {60000, 1001}, {60, 1}, {120000, 1001}, {120, 1}};

void frameNumbers()
{
	for (const Rate rate : kRates) {
		for (std::int64_t frame : {-100000LL, -7LL, -1LL}) {
			CHECK(Time::ofFrame(frame, rate).frameIndex(rate) == frame);
		}
		for (std::int64_t frame = 0; frame < 2000; ++frame) {
			CHECK(Time::ofFrame(frame, rate).frameIndex(rate) == frame);
			CHECK(Time::ofFrames(double(frame), rate).frameIndex(rate) == frame);
			for (const std::int32_t scale : {600, 1000, 2400, 24000, 30000, 48000, 90000}) {
				// A host rounds the frame's time to its nearest tick.
				const std::int64_t ticks = (2 * frame * rate.denominator * scale + rate.numerator) / (2 * std::int64_t{rate.numerator});
				CHECK(Time{ticks, scale}.frameIndex(rate) == frame);
			}
		}
	}
	// Below 600 the time is exact, so half a tick must not move it.
	CHECK((Time{1, 1}.frameIndex({24, 1}) == 24));
	CHECK((Time{24, 30}.frameIndex({30, 1}) == 24));
	CHECK((Time{24, 30}.frameIndex({24, 1}) == 19));
	CHECK((Time{std::numeric_limits<std::int64_t>::max(), 1}.frameIndex({120, 1}) > 0));
	CHECK((Time{std::numeric_limits<std::int64_t>::min(), 1}.frameIndex({120, 1}) < 0));
}

void times()
{
	CHECK((Time{1, 2} == Time{2, 4}));
	CHECK((Time{-1, 3} < Time{-1, 4}));
	CHECK((Time{1, 3} + Time{1, 6} == Time{1, 2}));
	CHECK((Time{1, 3} + Time{1, 6}).scale == 2);
	CHECK((Time{1, 4} - Time{1, 2} == Time{-1, 4}));
	// The two differ by less than a double tells apart.
	constexpr std::int32_t top = std::numeric_limits<std::int32_t>::max();
	CHECK((Time{std::int64_t{1000000} * top + 1, top} > Time{1000000, 1}));
	CHECK((Time{1, top} < Time{1, top - 1}));
	const Time rounded = Time{1, top} + Time{1, top - 1};
	CHECK(rounded.scale == top);
	CHECK(rounded.value == 2);
	CHECK((Time{5, 0} == Time{5, 1}));
	CHECK((Rate{30000, 1000} == Rate{30, 1}));
	CHECK(!(Rate{30000, 1001} == Rate{30, 1}));
	const Clip clip{Time::ofFrame(101, {25, 1}), {25, 1}};
	CHECK((clip.at(0) == Time{0, 1}));
	CHECK((clip.at(1) == Time{4, 1}));
	CHECK((clip.at(0.005) == Time{1, 50}));
	CHECK(std::abs(Time::ofFrames(12.5, {24, 1}).frames({24, 1}) - 12.5) < 1e-9);
}

void rectangles()
{
	CHECK((Rect{5, 5, 1, 1}.width() == 0));
	CHECK((Rect{0, 0, 2, 2}.intersect({3, 3, 4, 4}) == Rect{}));
	CHECK((Rect{0, 0, 2, 2}.intersect({1, -1, 4, 1}) == Rect{1, 0, 2, 1}));
	CHECK((Rect{}.unite({3, 3, 4, 4}) == Rect{3, 3, 4, 4}));
	CHECK((Rect{0, 0, 1, 1}.unite({3, 3, 4, 4}) == Rect{0, 0, 4, 4}));
	CHECK((Rect{0, 0, 1, 1}.grown(2) == Rect{-2, -2, 3, 3}));
	CHECK((Rect{}.grown(2) == Rect{}));
	CHECK((mix({0, 0, 0, 0}, {1, 1, 1, 1}, 0.25) == Pixel{0.25F, 0.25F, 0.25F, 0.25F}));
}

struct ToolPoint { double x{0}, y{0}; };
struct ToolColor { double r{0}, g{0}, b{0}, a{1}; };
template <typename A, typename B>
constexpr bool kNeither = !std::is_convertible_v<A, B> && !std::is_convertible_v<B, A>;
static_assert(std::is_convertible_v<ToolPoint, Point> && std::is_convertible_v<Point, ToolPoint>);
static_assert(std::is_convertible_v<ToolColor, RGBA> && std::is_convertible_v<RGBA, ToolColor>);
static_assert(kNeither<Pixel, RGBA> && kNeither<Pixel, ToolColor> && kNeither<RGB, RGBA> && kNeither<RGB, ToolColor> && kNeither<Point, Point3>);

void savedBytes()
{
	Bytes data;
	ByteWriter writer(data);
	writer.u8(7);
	writer.u16(0x1234);
	writer.i32(-2);
	writer.i64(-3);
	writer.f32(1.5F);
	writer.f64(-0.1);
	writer.text("Grüße");
	CHECK((Bytes(data.begin(), data.begin() + 7) == Bytes{7, 0x34, 0x12, 0xFE, 0xFF, 0xFF, 0xFF}));

	const auto readAll = [](std::span<const std::uint8_t> in) {
		ByteReader reader(in);
		std::uint8_t a = 0;
		std::uint16_t b = 0;
		std::int32_t c = 0;
		std::int64_t d = 0;
		float e = 0;
		double f = 0;
		std::string g;
		const bool all = reader.u8(a) && reader.u16(b) && reader.i32(c) && reader.i64(d) && reader.f32(e) && reader.f64(f) && reader.text(g);
		return all && reader.done() && a == 7 && b == 0x1234 && c == -2 && d == -3 && e == 1.5F && f == -0.1 && g == "Grüße";
	};
	CHECK(readAll(data));
	for (std::size_t length = 0; length < data.size(); ++length) {
		CHECK(!readAll(std::span(data).first(length)));
	}
	data.push_back(0);
	CHECK(!readAll(data));

	// A length far past the end takes nothing, and no later read succeeds on what is left.
	const Bytes damaged{0xFF, 0xFF, 0xFF, 0x7F, 1, 2, 3, 4, 5, 6, 7, 8};
	ByteReader reader(damaged);
	std::string text = "kept";
	std::uint32_t number = 9;
	CHECK(!reader.text(text));
	CHECK(text == "kept");
	CHECK(!reader.u32(number));
	CHECK(number == 9);
	CHECK(!reader.done());
}

void errors()
{
	CHECK(Error::none().ok());
	const Error error = Error::make(ErrorCode::NotFound, "No file", "path");
	CHECK(error);
	CHECK(error.detail() == "path");
	CHECK(static_cast<int>(ErrorCode::Memory) == 8);
}

}  // namespace

int main()
{
	frameNumbers();
	times();
	rectangles();
	savedBytes();
	errors();
	return check::result("values");
}
