// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  saved.hpp
	@brief The author's own types in a project.
*/
#pragma once

#include <opengrip/values.hpp>

#include <concepts>
#include <optional>

namespace opengrip {
inline namespace v0 {

/*! What a type supplies to be saved. `decode` gets the version that wrote the data and has to read all of it. */
template <typename T>
concept Saved = std::default_initializable<T> && std::copy_constructible<T> && std::equality_comparable<T> && requires(const T& value, T& out, ByteWriter& writer, ByteReader& reader) {
	{ T::kVersion } -> std::convertible_to<std::uint16_t>;
	{ value.encode(writer) } -> std::same_as<void>;
	{ T::decode(reader, std::uint16_t{}, out) } -> std::same_as<bool>;
};

namespace detail {

/*! Puts a type's bytes into the form `GFLT`, and takes them out. Nothing for damaged data. */
Bytes wrapSaved(std::uint16_t version, const Bytes& payload);
struct SavedPayload {
	std::uint16_t version{0};
	Bytes bytes;
};
std::optional<SavedPayload> unwrapSaved(std::span<const std::uint8_t> data);

template <Saved T>
Bytes encodeSaved(const T& value)
{
	Bytes payload;
	ByteWriter writer(payload);
	value.encode(writer);
	return wrapSaved(T::kVersion, payload);
}

/*! Nothing for damaged data, for data of a newer version, and for data `decode` does not read to its end. */
template <Saved T>
std::optional<T> decodeSaved(std::span<const std::uint8_t> data)
{
	const std::optional<SavedPayload> payload = unwrapSaved(data);
	if (!payload || payload->version > T::kVersion) {
		return std::nullopt;
	}
	ByteReader reader(payload->bytes);
	T out{};
	return T::decode(reader, payload->version, out) && reader.done() ? std::optional<T>(std::move(out)) : std::nullopt;
}

template <typename T>
concept Interpolated = requires(const T& a, const T& b) { { T::interpolate(a, b, 0.5) } -> std::convertible_to<T>; };

/*! The bytes between two keyframes. A type without `interpolate` keeps its value until the next one. */
template <Saved T>
Bytes betweenSaved(const Bytes& from, const Bytes& to, double amount)
{
	if constexpr (Interpolated<T>) {
		const std::optional<T> a = decodeSaved<T>(from);
		const std::optional<T> b = decodeSaved<T>(to);
		if (a && b) {
			return encodeSaved<T>(T::interpolate(*a, *b, amount));
		}
	}
	return amount < 1 ? from : to;
}

}  // namespace detail

}  // namespace v0
}  // namespace opengrip
