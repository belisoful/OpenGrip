// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  memory.hpp
	@brief The operations of a frame on pixels in memory.
*/
#pragma once

#include <opengrip/render.hpp>

namespace opengrip {
inline namespace v0 {
namespace detail {

/*! Takes a position to another plane, with perspective. The numbers go row by row. */
struct Projection {
	std::array<double, 9> m{1, 0, 0, 0, 1, 0, 0, 0, 1};
	/*! From positions in `area` to the four places of its corners. Nothing when they have no area. */
	static std::optional<Projection> toCorners(const Rect& area, const std::array<Point, 4>& to);
	std::optional<Projection> inverse() const;
	/*! Nothing at or behind the horizon. */
	std::optional<Point> apply(Point position) const;
	/*! This after `first`. */
	Projection after(const Projection& first) const;
};

/*! `copy`, `over`, `place`, and `dissolve` over `image` and `forEachRow`. */
class MemoryDevice : public Device {
public:
	explicit MemoryDevice(Alpha alpha) : straight_(alpha == Alpha::Straight) {}
	Error copy(Input input) const override;
	Error over(Input input, const Picture& picture, Point center) const override;
	Error place(Input input, const std::array<Point, 4>& to, double opacity) const override;
	Error dissolve(Input from, Input to, double amount) const override;

protected:
	bool straight() const { return straight_; }

private:
	template <typename Work>
	Error premultiplied(const Work& work) const;
	bool straight_;
};

Pixel multiplied(const Pixel& straight);
/*! Color times alpha as straight color. A transparent pixel is black. */
Pixel divided(const Pixel& premultiplied);

/*! What a run does wrong with the kernel's keys, a line for each. */
std::vector<std::string> kernelMistakes(const Kernel& kernel, const KernelRun& run);

}  // namespace detail
}  // namespace v0
}  // namespace opengrip
