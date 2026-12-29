// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  render.hpp
	@brief One frame, or one tile of it, as a render sees it.
*/
#pragma once

#include <opengrip/prepare.hpp>

#include <array>

namespace opengrip {
inline namespace v0 {

namespace detail {

/*! The adapter's side of one render. */
class Device {
public:
	virtual ~Device() = default;
	virtual const Grid& grid() const = 0;
	virtual bool cancelled() const = 0;
	/*! An image of the plan, in memory. A second call gives the same pixels. */
	virtual Image image(Input input) const = 0;
	/*! What the image covers as a whole, also where the plan requested a part. */
	virtual Rect whole(Input input) const = 0;
	/*! Calls `work` for each row of the output, on several threads, with the pixels to fill and the column of the
	    first one. */
	using Row = std::function<void(int row, int column, std::span<Pixel> pixels)>;
	virtual Error forEachRow(const Row& work) const = 0;
	virtual Error run(const Kernel& kernel, const KernelRun& run) const = 0;
	virtual Error copy(Input input) const = 0;
	virtual Error over(Input input, const Picture& picture, Point center) const = 0;
	virtual Error place(Input input, const std::array<Point, 4>& to, double opacity) const = 0;
	virtual Error dissolve(Input from, Input to, double amount) const = 0;
};

}  // namespace detail

class Frame {
public:
	Frame(const detail::Context& context, const detail::Plan& plan, const detail::Device& device) : context_(&context), plan_(&plan), device_(&device) {}

	template <Readable Handle>
	typename Handle::Value value(const Handle& handle) const { return detail::readValue(*context_, handle); }
	/*! What `prepare` kept. An effect that kept no `T` fails to render. */
	template <typename T>
	const T& kept() const { return *static_cast<const T*>(kept(detail::typeKey<T>())); }
	Records records(const Analysis& analysis) const { return Records(context_->reader->records(analysis.key())); }
	double progress() const { return context_->moment.progress; }
	Time time() const { return context_->moment.time; }
	std::int64_t frameIndex() const { return context_->moment.frameIndex; }
	std::optional<Clip> clip() const { return context_->moment.clip; }
	Size size() const { return context_->moment.size; }
	Point scale() const { return context_->moment.scale; }
	const EffectId& effectId() const { return context_->moment.effectId; }
	const Host& host() const { return *context_->moment.host; }
	/*! `forEachPixel` and `run` ask by themselves. */
	bool cancelled() const { return device_->cancelled(); }

	/*! An image that `prepare` requested. */
	Image image(Input input) const;
	/*! Computes every output pixel, on several threads. */
	template <typename Work>
		requires std::is_invocable_r_v<Pixel, const Work&, const Place&>
	Error forEachPixel(const Work& work) const
	{
		const detail::Grid& grid = device_->grid();
		return device_->forEachRow([&](int row, int column, std::span<Pixel> pixels) {
			for (Pixel& pixel : pixels) {
				pixel = work(grid.place(column++, row));
			}
		});
	}
	template <typename Work>
		requires std::is_invocable_r_v<Pixel, const Work&, const Pixel&, const Place&>
	Error forEachPixel(Input input, const Work& work) const
	{
		const Image source = image(input);
		return forEachPixel([&](const Place& place) { return work(source.at(place), place); });
	}

	Error run(const Kernel& kernel, std::initializer_list<KernelValue> values) const { return run(kernel, KernelRun{values}); }
	Error run(const Kernel& kernel, const KernelRun& run) const;

	Error copy(Input input) const;
	/*! Draws a picture over an input, with its center at a position. */
	Error over(Input input, const Picture& picture, Point center) const;
	/*! `to` gives the place of each corner of the input, from the lower left, counterclockwise. The corners are
	    those of `Prepare::areaOf`, and `prepare` requests the part of the input that shows. */
	Error place(Input input, const std::array<Point, 4>& to, double opacity = 1) const;
	Error dissolve(Input from, Input to, double amount) const;

private:
	const void* kept(const void* type) const;
	/*! Logs an input that `prepare` did not request. */
	void expect(Input input) const;
	const detail::Context* context_;
	const detail::Plan* plan_;
	const detail::Device* device_;
};

}  // namespace v0
}  // namespace opengrip
