// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  kernel.hpp
	@brief Slang kernels, and the images an effect makes.
*/
#pragma once

#include <opengrip/effect.hpp>

namespace opengrip {
inline namespace v0 {

/*! The effect's name for an image it reads. An author's own start at 10. */
struct Input {
	int number{0};
	friend constexpr auto operator<=>(const Input&, const Input&) = default;
};
inline constexpr Input kInput{1};
/*! The incoming image of a transition. `kInput` is the outgoing one. */
inline constexpr Input kNext{2};

/*! A Slang kernel with its builds, as the plug-in's build embeds it. */
class Kernel : public Part {
public:
	explicit Kernel(const EmbeddedKernel& kernel) : embedded_(&kernel) {}
	const EmbeddedKernel& embedded() const { return *embedded_; }

private:
	const EmbeddedKernel* embedded_;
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
	template <typename Work>
		requires std::is_invocable_r_v<Pixel, const Work&, int, int>
	static Picture make(int columns, int rows, const Work& work)
	{
		if (columns <= 0 || rows <= 0) {
			return {};
		}
		std::vector<Pixel> pixels;
		pixels.reserve(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows));
		for (int row = 0; row < rows; ++row) {
			for (int column = 0; column < columns; ++column) {
				pixels.push_back(work(column, row));
			}
		}
		return {columns, rows, std::move(pixels)};
	}
	/*! `pixels` go from the lowest row to the highest. */
	Picture(int columns, int rows, std::vector<Pixel> pixels) : columns_(columns), rows_(rows), pixels_(std::make_shared<const std::vector<Pixel>>(std::move(pixels))) {}
	bool empty() const { return pixels_ == nullptr; }
	int columns() const { return columns_; }
	int rows() const { return rows_; }
	/*! Null for an empty picture. */
	const Pixel* pixels() const { return pixels_ != nullptr ? pixels_->data() : nullptr; }

private:
	int columns_{0}, rows_{0};
	std::shared_ptr<const std::vector<Pixel>> pixels_;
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

}  // namespace v0
}  // namespace opengrip
