// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  OverlayParts.hpp
	@brief An effect's on-screen parts inside the host's overlay.
*/
#pragma once

#include "AppliedEffect.hpp"

#include <ofxgrip/core/Overlay.hpp>

namespace opengrip {
inline namespace v0 {
namespace ofx {

/*! The parts that the effect's `overlay` hook adds. They stand in the image's own plane, and the control moves them to
    the host's. */
std::unique_ptr<grip::OverlayControl> makeOverlay(AppliedEffect& effect, grip::OverlayParameters& parameters);

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
