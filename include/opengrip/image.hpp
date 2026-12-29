// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  image.hpp
	@brief Pixels in memory, and the grid a render puts them on.
*/
#pragma once

#include <opengrip/values.hpp>

#include <cmath>
#include <cstddef>
#include <memory>

namespace opengrip {
inline namespace v0 {

/*! The center of an output pixel, as a position, and its place in the grid of this render. Rows count up. */
struct Place {
	double x{0}, y{0};
	int column{0}, row{0};
};

namespace detail {

/*! The pixels of a render. `start` is the position of the lower left corner of the pixel (0, 0). */
struct Grid {
	Point start{};
	Point scale{1, 1};
	Place place(int column, int row) const { return {start.x + (column + 0.5) / scale.x, start.y + (row + 0.5) / scale.y, column, row}; }
	double column(double x) const { return (x - start.x) * scale.x; }
	double row(double y) const { return (y - start.y) * scale.y; }
	friend bool operator==(const Grid&, const Grid&) = default;
};

/*! A part of a grid. `right` and `top` are outside. */
struct Cells {
	int left{0}, bottom{0}, right{0}, top{0};
	int columns() const { return right > left ? right - left : 0; }
	int rows() const { return top > bottom ? top - bottom : 0; }
	bool empty() const { return columns() == 0 || rows() == 0; }
	friend bool operator==(const Cells&, const Cells&) = default;
};

/*! The smallest cells that cover an area. */
Cells covering(const Grid& grid, const Rect& area);
Rect areaOf(const Grid& grid, const Cells& cells);

struct ImageData {
	Grid grid{};
	Cells cells{};
	/*! The pixel at the left of the lowest row, in the color of `EffectDescriptor::alpha`. */
	const Pixel* pixels{nullptr};
	/*! From a row to the one above, in pixels. */
	std::ptrdiff_t step{0};
	/*! Keeps the pixels alive. */
	std::shared_ptr<const void> owner;
};

}  // namespace detail

/*! Pixels in memory. A copy is cheap. Outside its area an image is transparent black. */
class Image {
public:
	Image() = default;
	explicit Image(std::shared_ptr<const detail::ImageData> data) : data_(std::move(data)) {}
	bool empty() const { return data_ == nullptr || data_->cells.empty(); }
	Rect area() const { return empty() ? Rect{} : detail::areaOf(data_->grid, data_->cells); }
	Pixel at(const Place& place) const { return data_ != nullptr ? cell(place.column, place.row) : Pixel{}; }
	/*! Blended from the four pixels around a position. */
	Pixel sample(Point position) const;
	Pixel average() const;
	const detail::ImageData* data() const { return data_.get(); }

private:
	Pixel cell(int column, int row) const
	{
		const detail::Cells& cells = data_->cells;
		if (column < cells.left || column >= cells.right || row < cells.bottom || row >= cells.top) {
			return {};
		}
		return data_->pixels[(row - cells.bottom) * data_->step + (column - cells.left)];
	}
	std::shared_ptr<const detail::ImageData> data_;
};

}  // namespace v0
}  // namespace opengrip
