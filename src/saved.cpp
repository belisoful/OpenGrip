// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include <opengrip/saved.hpp>
#include <opengrip/tools.hpp>

#include <ofxgrip/core/FlatType.hpp>

#include <limits>

namespace opengrip {
inline namespace v0 {
namespace detail {

namespace {

/*! Any type's bytes, as the library's stored form sees them. The library writes the form, so it is the same bytes. */
struct Payload {
	static constexpr std::uint16_t kVersion = std::numeric_limits<std::uint16_t>::max();
	std::uint16_t version{0};
	Bytes bytes;
	bool operator==(const Payload&) const = default;
	void encode(tools::ByteWriter& writer) const
	{
		for (const std::uint8_t byte : bytes) {
			writer.u8(byte);
		}
	}
	static bool decode(tools::ByteReader& reader, std::uint16_t version, Payload& out)
	{
		out.version = version;
		for (std::uint8_t byte = 0; reader.u8(byte);) {
			out.bytes.push_back(byte);
		}
		return true;
	}
};

class PayloadType final : public tools::FlatTypeOf<Payload> {
public:
	explicit PayloadType(std::uint16_t version) : version_(version) {}
	std::uint16_t version() const noexcept override { return version_; }

private:
	std::uint16_t version_;
};

}  // namespace

Bytes wrapSaved(std::uint16_t version, const Bytes& payload)
{
	const Payload value{version, payload};
	return PayloadType(version).flatten(&value);
}

std::optional<SavedPayload> unwrapSaved(std::span<const std::uint8_t> data)
{
	const auto value = PayloadType(Payload::kVersion).unflatten(data);
	if (!value) {
		return std::nullopt;
	}
	const auto& payload = *static_cast<const Payload*>(value.value().get());
	return SavedPayload{payload.version, payload.bytes};
}

}  // namespace detail
}  // namespace v0
}  // namespace opengrip
