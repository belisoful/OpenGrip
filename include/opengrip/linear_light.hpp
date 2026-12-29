// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  linear_light.hpp
	@brief Linear light in place of display values.
*/
#pragma once

#include <opengrip/effect.hpp>

namespace opengrip {
inline namespace v0 {

/*! The effect computes in linear light. Where the host does not name its color space, a menu under this number asks the
    user. */
class LinearLight : public Part {
public:
	LinearLight(ParameterId menu, std::string key) : menu_(menu), key_(std::move(key)) {}
	ParameterId menu() const { return menu_; }
	const std::string& key() const { return key_; }

private:
	ParameterId menu_;
	std::string key_;
};

}  // namespace v0
}  // namespace opengrip
