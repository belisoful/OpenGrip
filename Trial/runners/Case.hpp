// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// The case files, the input pictures, and the stored frames that every runner shares.
#pragma once

#include <nlohmann/json.hpp>

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace trial {

using Json = nlohmann::ordered_json;

inline constexpr int kWidth = 64;
inline constexpr int kHeight = 48;
/*! The clip is ten seconds at 24000/1001 frames a second, because AEGrip's mini host has no other. */
inline constexpr int kFrames = 240;

/*! A straight color. */
using Color = std::array<float, 4>;
/*! The color at a full-size position with y up, in a frame. */
using Painter = std::function<Color(double x, double y, int frame)>;

inline Color source(double x, double y, int) { return {float(x / kWidth), float(y / kHeight), 0.5f, float(0.25 + 0.75 * y / kHeight)}; }
inline Color next(double x, double y, int) { return {float(1 - x / kWidth), 0.25f, float(y / kHeight), float(1 - 0.5 * x / kWidth)}; }
/*! Every frame has another brightness. */
inline Color fading(double x, double y, int frame)
{
	const float level = float((0.2 + frame / 480.0) * (x < kWidth / 2.0 ? 1 : 0.5));
	return {level, level * float(y / kHeight), level, 1};
}

inline Json load(const std::string& path)
{
	std::ifstream in(path);
	if (!in) {
		throw std::runtime_error("cannot read " + path);
	}
	return Json::parse(in);
}

inline Painter painterOf(const Json& file) { return file.value("picture", "source") == "fading" ? fading : source; }

/*! A rendered part of the image: premultiplied, the lowest row first. */
struct Stored {
	std::array<int, 4> bounds{};  /*!< Left, bottom, right, top, in the pixels of the render. */
	std::vector<float> pixels;
	std::string device{"CPU"};
	std::string control;  /*!< Where the control of the parameter `control` is. */
	Json params = Json::object();  /*!< The values after the case, in OpenGrip's units. */

	void put(const Color& premultiplied) { pixels.insert(pixels.end(), premultiplied.begin(), premultiplied.end()); }
};

/*! The part of the render a case asks for, in the pixels of the render. */
inline std::array<int, 4> windowOf(const Json& one)
{
	if (one.contains("tile")) {
		return one["tile"].get<std::array<int, 4>>();
	}
	const double scale = one.value("scale", 1.0);
	return {0, 0, int(kWidth * scale), int(kHeight * scale)};
}

inline std::vector<double> numbersOf(const Json& value) { return value.is_array() ? value.get<std::vector<double>>() : std::vector<double>{value.get<double>()}; }

/*! Runs every case. A case that throws is stored as a failure with its reason. */
inline int runAll(const Json& file, const std::filesystem::path& folder, const std::function<Stored(const Json& one)>& run)
{
	std::filesystem::create_directories(folder);
	int failures = 0;
	for (const Json& one : file["cases"]) {
		const std::string name = one["name"];
		const std::filesystem::path path = folder / (name + ".frame");
		Json header;
		Stored stored;
		try {
			stored = run(one);
			header = {{"bounds", stored.bounds}, {"device", stored.device}, {"params", stored.params}, {"control", stored.control}};
		} catch (const std::exception& e) {
			header = {{"error", e.what()}};
			++failures;
		}
		std::ofstream out(path, std::ios::binary);
		out << header.dump() << "\n";
		out.write(reinterpret_cast<const char*>(stored.pixels.data()), std::streamsize(stored.pixels.size() * sizeof(float)));
	}
	std::cout << file["effect"].get<std::string>() << ": " << file["cases"].size() - std::size_t(failures) << " of " << file["cases"].size() << " cases rendered into " << folder.string() << "\n";
	return failures;
}

}  // namespace trial
