// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  controls.hpp
	@brief The parameters as an overlay or a view reaches them.
*/
#pragma once

#include <opengrip/changes.hpp>

namespace opengrip {
inline namespace v0 {

/*! The parameters as a control reaches them. A write is accepted during a pointer or key event. */
class ControlValues : public Values {
public:
	ControlValues(const detail::Context& context, detail::Access& access) : Values(context), access_(&access) {}
	template <Readable Handle>
	Error set(const Handle& handle, const std::type_identity_t<typename Handle::Value>& value) { return detail::writeValue(context(), *access_, handle, value); }

private:
	detail::Access* access_;
};

class Overlay {
public:
	explicit Overlay(ControlValues& values) : values_(&values) {}
	/*! It lives as long as the parts. */
	ControlValues& values() { return *values_; }
	void add(std::unique_ptr<OverlayPart> part) { parts_.push_back(std::move(part)); }
	std::vector<std::unique_ptr<OverlayPart>> take() { return std::move(parts_); }

private:
	ControlValues* values_;
	std::vector<std::unique_ptr<OverlayPart>> parts_;
};

}  // namespace v0
}  // namespace opengrip
