// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include <opengrip/image.hpp>
#include <opengrip/kernel.hpp>

#include <ofxgrip/core/Curve.hpp>
#include <ofxgrip/core/Gradient.hpp>
#include <ofxgrip/core/PixelF.hpp>
#include <ofxgrip/core/TextImage.hpp>

#include <algorithm>

namespace opengrip {
inline namespace v0 {

namespace detail {

namespace {

/*! A cell that an edge misses by a rounding error does not count. */
constexpr double kSlack = 1e-6;

int cell(double edge)
{
	constexpr double kFar = 1 << 28;
	return edge > -kFar ? static_cast<int>(edge < kFar ? edge : kFar) : static_cast<int>(-kFar);
}

}  // namespace

Cells covering(const Grid& grid, const Rect& area)
{
	if (area.empty()) {
		return {};
	}
	const Cells cells{cell(std::floor(grid.column(area.x1) + kSlack)), cell(std::floor(grid.row(area.y1) + kSlack)), cell(std::ceil(grid.column(area.x2) - kSlack)), cell(std::ceil(grid.row(area.y2) - kSlack))};
	return cells.empty() ? Cells{} : cells;
}

Rect areaOf(const Grid& grid, const Cells& cells)
{
	return {grid.start.x + cells.left / grid.scale.x, grid.start.y + cells.bottom / grid.scale.y, grid.start.x + cells.right / grid.scale.x, grid.start.y + cells.top / grid.scale.y};
}

}  // namespace detail

Pixel Image::sample(Point position) const
{
	if (empty() || !std::isfinite(position.x) || !std::isfinite(position.y)) {
		return {};
	}
	const double x = data_->grid.column(position.x) - 0.5;
	const double y = data_->grid.row(position.y) - 0.5;
	const double left = std::floor(x);
	const double bottom = std::floor(y);
	const int column = detail::cell(left);
	const int row = detail::cell(bottom);
	return mix(mix(cell(column, row), cell(column + 1, row), x - left), mix(cell(column, row + 1), cell(column + 1, row + 1), x - left), y - bottom);
}

Pixel Image::average() const
{
	if (empty()) {
		return {};
	}
	const detail::Cells& cells = data_->cells;
	double sum[4]{};
	for (int row = cells.bottom; row < cells.top; ++row) {
		const Pixel* pixel = data_->pixels + (row - cells.bottom) * data_->step;
		for (int i = 0; i < cells.columns(); ++i, ++pixel) {
			sum[0] += static_cast<double>(pixel->r);
			sum[1] += static_cast<double>(pixel->g);
			sum[2] += static_cast<double>(pixel->b);
			sum[3] += static_cast<double>(pixel->a);
		}
	}
	const double count = static_cast<double>(cells.columns()) * cells.rows();
	return {static_cast<float>(sum[0] / count), static_cast<float>(sum[1] / count), static_cast<float>(sum[2] / count), static_cast<float>(sum[3] / count)};
}

// ---- pictures -----------------------------------------------------------------------------------------

namespace {

/*! A tool's image as a picture, with color times alpha. */
Picture pictureOf(const tools::ImageBuffer& image)
{
	const tools::ImageView view = image.view();
	const tools::RectI& bounds = view.desc.bounds;
	const bool straight = view.desc.premultiplication == tools::Premultiplication::Unpremultiplied;
	return Picture::make(bounds.width(), bounds.height(), [&](int column, int row) {
		const tools::PixelF in = tools::readPixel(view, bounds.x1 + column, bounds.y1 + row);
		const tools::PixelF out = straight ? in.premultiplied() : in;
		return Pixel{out.r, out.g, out.b, out.a};
	});
}

}  // namespace

Picture textPicture(std::string_view text, const TextStyle& style)
{
	tools::TextStyle wanted;
	if (!style.font.empty()) {
		wanted.family = style.font;
	}
	wanted.size = style.size;
	wanted.color = style.color;
	wanted.bold = style.bold;
	wanted.italic = style.italic;
	const std::optional<tools::ImageBuffer> image = tools::textImage(text, wanted, 0);
	return image ? pictureOf(*image) : Picture();
}

Picture gradientPicture(const Gradient& gradient)
{
	return pictureOf(tools::gradientImage(gradient, 256));
}

Picture curvesPicture(const Curves& curves, const std::vector<CurveChannel>& channels)
{
	return channels.empty() ? Picture() : pictureOf(tools::curveSetImage(curves, channels, 256));
}

}  // namespace v0
}  // namespace opengrip
