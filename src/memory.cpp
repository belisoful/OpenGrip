// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include <opengrip/detail/memory.hpp>

#include <ofxgrip/core/KernelLayout.hpp>
#include <ofxgrip/core/KernelMetadata.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <set>

namespace opengrip {
inline namespace v0 {
namespace detail {

Pixel multiplied(const Pixel& straight)
{
	return {straight.r * straight.a, straight.g * straight.a, straight.b * straight.a, straight.a};
}

Pixel divided(const Pixel& premultiplied)
{
	const float a = premultiplied.a;
	return a > 0 ? Pixel{premultiplied.r / a, premultiplied.g / a, premultiplied.b / a, a} : Pixel{};
}

// ---- perspective --------------------------------------------------------------------------------------

Projection Projection::after(const Projection& first) const
{
	Projection out;
	for (std::size_t row = 0; row < 3; ++row) {
		for (std::size_t column = 0; column < 3; ++column) {
			out.m[row * 3 + column] = m[row * 3] * first.m[column] + m[row * 3 + 1] * first.m[3 + column] + m[row * 3 + 2] * first.m[6 + column];
		}
	}
	return out;
}

std::optional<Projection> Projection::inverse() const
{
	const auto minor = [this](std::size_t a, std::size_t b, std::size_t c, std::size_t d) { return m[a] * m[d] - m[b] * m[c]; };
	const Projection out{{minor(4, 5, 7, 8), minor(2, 1, 8, 7), minor(1, 2, 4, 5), minor(5, 3, 8, 6), minor(0, 2, 6, 8), minor(2, 0, 5, 3), minor(3, 4, 6, 7), minor(1, 0, 7, 6), minor(0, 1, 3, 4)}};
	const double determinant = m[0] * out.m[0] + m[1] * out.m[3] + m[2] * out.m[6];
	double largest = 0;
	for (const double value : m) {
		largest = std::max(largest, std::abs(value));
	}
	if (!std::isfinite(determinant) || std::abs(determinant) <= 1e-15 * largest * largest * largest) {
		return std::nullopt;
	}
	Projection scaled = out;
	for (double& value : scaled.m) {
		value /= determinant;
	}
	return scaled;
}

std::optional<Point> Projection::apply(Point position) const
{
	const double w = m[6] * position.x + m[7] * position.y + m[8];
	if (!(w > 1e-12)) {
		return std::nullopt;
	}
	return Point{(m[0] * position.x + m[1] * position.y + m[2]) / w, (m[3] * position.x + m[4] * position.y + m[5]) / w};
}

std::optional<Projection> Projection::toCorners(const Rect& area, const std::array<Point, 4>& to)
{
	if (area.empty()) {
		return std::nullopt;
	}
	// From the unit square: the equations of its four corners, solved for the two numbers of the perspective.
	const auto& [p0, p1, p2, p3] = to;
	const Point a{p1.x - p2.x, p1.y - p2.y};
	const Point b{p3.x - p2.x, p3.y - p2.y};
	const Point c{p0.x - p1.x + p2.x - p3.x, p0.y - p1.y + p2.y - p3.y};
	const double determinant = a.x * b.y - b.x * a.y;
	if (determinant == 0 || !std::isfinite(determinant)) {
		return std::nullopt;
	}
	const double g = (c.x * b.y - b.x * c.y) / determinant;
	const double h = (a.x * c.y - c.x * a.y) / determinant;
	const Projection fromUnit{{p1.x - p0.x + g * p1.x, p3.x - p0.x + h * p3.x, p0.x, p1.y - p0.y + g * p1.y, p3.y - p0.y + h * p3.y, p0.y, g, h, 1}};
	const Projection toUnit{{1 / area.width(), 0, -area.x1 / area.width(), 0, 1 / area.height(), -area.y1 / area.height(), 0, 0, 1}};
	const Projection whole = fromUnit.after(toUnit);
	return whole.inverse() ? std::optional<Projection>(whole) : std::nullopt;
}

// ---- the operations -----------------------------------------------------------------------------------

/*! Fills the output with what `work` gives as color times alpha. */
template <typename Work>
Error MemoryDevice::premultiplied(const Work& work) const
{
	return forEachRow([&](int row, int column, std::span<Pixel> pixels) {
		for (Pixel& pixel : pixels) {
			const Pixel out = work(grid().place(column++, row));
			pixel = straight_ ? divided(out) : out;
		}
	});
}

Error MemoryDevice::copy(Input input) const
{
	const Image source = image(input);
	return forEachRow([&](int row, int column, std::span<Pixel> pixels) {
		for (Pixel& pixel : pixels) {
			pixel = source.at(grid().place(column++, row));
		}
	});
}

Error MemoryDevice::over(Input input, const Picture& picture, Point center) const
{
	const Image source = image(input);
	const int left = static_cast<int>(std::lround(grid().column(center.x) - picture.columns() / 2.0));
	const int bottom = static_cast<int>(std::lround(grid().row(center.y) - picture.rows() / 2.0));
	return forEachRow([&](int row, int column, std::span<Pixel> pixels) {
		for (Pixel& pixel : pixels) {
			const Place at = grid().place(column++, row);
			pixel = source.at(at);
			const int x = at.column - left;
			const int y = at.row - bottom;
			if (x < 0 || y < 0 || x >= picture.columns() || y >= picture.rows()) {
				continue;
			}
			const Pixel top = picture.pixels()[static_cast<std::ptrdiff_t>(y) * picture.columns() + x];
			if (top == Pixel{}) {
				continue;
			}
			const Pixel under = straight_ ? multiplied(pixel) : pixel;
			const float rest = 1 - top.a;
			const Pixel out{top.r + under.r * rest, top.g + under.g * rest, top.b + under.b * rest, top.a + under.a * rest};
			pixel = straight_ ? divided(out) : out;
		}
	});
}

/*! The samples along one side of a pixel, so that a smaller image keeps soft edges. The host libraries' stages count them
    in the same way. */
static int samplesOf(const Projection& back, const std::array<Point, 4>& to, Point scale, Point sourceScale)
{
	double step = 1;
	for (const Point corner : to) {
		const std::optional<Point> here = back.apply(corner);
		for (const Point next : {Point{corner.x + 1 / scale.x, corner.y}, Point{corner.x, corner.y + 1 / scale.y}}) {
			const std::optional<Point> there = back.apply(next);
			if (here && there) {
				step = std::max(step, std::hypot((there->x - here->x) * sourceScale.x, (there->y - here->y) * sourceScale.y));
			}
		}
	}
	return static_cast<int>(std::ceil(std::min(step, 8.0) - 1e-6));
}

Error MemoryDevice::place(Input input, const std::array<Point, 4>& to, double opacity) const
{
	const Image source = image(input);
	const std::optional<Projection> there = Projection::toCorners(whole(input), to);
	const std::optional<Projection> back = there ? there->inverse() : std::nullopt;
	if (!back || source.empty()) {
		return premultiplied([](const Place&) { return Pixel{}; });
	}
	// Straight colors are multiplied before they blend with a transparent neighbor.
	Image blended = source;
	if (straight_) {
		const ImageData& data = *source.data();
		auto pixels = std::make_shared<std::vector<Pixel>>();
		pixels->reserve(static_cast<std::size_t>(data.cells.columns()) * static_cast<std::size_t>(data.cells.rows()));
		for (int row = 0; row < data.cells.rows(); ++row) {
			std::transform(data.pixels + row * data.step, data.pixels + row * data.step + data.cells.columns(), std::back_inserter(*pixels), multiplied);
		}
		const Pixel* first = pixels->data();
		blended = Image(std::make_shared<const ImageData>(ImageData{data.grid, data.cells, first, data.cells.columns(), std::move(pixels)}));
	}
	const int samples = samplesOf(*back, to, grid().scale, source.data()->grid.scale);
	const float share = static_cast<float>(opacity / (samples * samples));
	return premultiplied([&](const Place& at) {
		Pixel sum;
		for (int i = 0; i < samples * samples; ++i) {
			const double x = (i % samples + 0.5) / samples - 0.5;
			const double y = (i / samples + 0.5) / samples - 0.5;
			if (const std::optional<Point> from = back->apply({at.x + x / grid().scale.x, at.y + y / grid().scale.y})) {
				const Pixel one = blended.sample(*from);
				sum = {sum.r + one.r, sum.g + one.g, sum.b + one.b, sum.a + one.a};
			}
		}
		return Pixel{sum.r * share, sum.g * share, sum.b * share, sum.a * share};
	});
}

Error MemoryDevice::dissolve(Input from, Input to, double amount) const
{
	const Image first = image(from);
	const Image second = image(to);
	return premultiplied([&](const Place& at) {
		const Pixel a = first.at(at);
		const Pixel b = second.at(at);
		return straight_ ? mix(multiplied(a), multiplied(b), amount) : mix(a, b, amount);
	});
}

// ---- kernels ------------------------------------------------------------------------------------------

std::vector<std::string> kernelMistakes(const Kernel& kernel, const KernelRun& run)
{
	const EmbeddedKernel& embedded = kernel.embedded();
	const std::string name = "The kernel \"" + std::string(embedded.name) + "\"";
	tools::KernelMetadata metadata;
	if (const Error error = tools::KernelMetadata::scan({reinterpret_cast<const char*>(embedded.slangSource), embedded.slangLength}, metadata)) {
		return {name + " has metadata that cannot be read: " + error.detail()};
	}
	std::vector<std::string> mistakes;
	std::set<std::string, std::less<>> given;
	const auto use = [&](std::string_view key, bool image) {
		const tools::KernelBinding* binding = metadata.bindingForKey(key);
		if (binding == nullptr) {
			mistakes.push_back(name + " has no key \"" + std::string(key) + "\".");
		} else if ((binding->type == tools::ParameterType::ImageRef) != image) {
			mistakes.push_back(name + " takes " + (image ? "a value" : "an image") + " for the key \"" + std::string(key) + "\".");
		}
		if (!given.insert(std::string(key)).second) {
			mistakes.push_back(name + " is given the key \"" + std::string(key) + "\" twice.");
		}
	};
	for (const KernelValue& value : run.values) {
		use(value.key, false);
	}
	for (const auto& [key, input] : run.images) {
		use(key, true);
	}
	for (const auto& [key, picture] : run.pictures) {
		use(key, true);
	}
	// The metadata can describe a control whose value only the effect reads. The layout has what the kernel reads.
	tools::KernelLayout layout;
	if (const Error error = tools::KernelLayout::parse({reinterpret_cast<const char*>(embedded.cppLayout), embedded.cppLayoutLength}, layout)) {
		mistakes.push_back(name + " has a layout that cannot be read: " + error.detail());
		return mistakes;
	}
	for (const tools::KernelBinding& binding : metadata.bindings) {
		const bool read = layout.memberNamed(binding.key) != nullptr || layout.textureNamed(binding.key) != nullptr || layout.constantNamed(binding.key) != nullptr;
		if (read && !given.contains(binding.key)) {
			mistakes.push_back(name + " is not given the key \"" + binding.key + "\".");
		}
	}
	return mistakes;
}

}  // namespace detail
}  // namespace v0
}  // namespace opengrip
