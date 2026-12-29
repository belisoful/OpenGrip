// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  tools.hpp
	@brief The types of the host library that effects use. It is the one header of the SDK that includes one.

	The list is closed. A name joins it with the first example that needs it (section 12 of `Docs/API.md`).
*/
#pragma once

#if defined(OPENGRIP_HOST_OFX)
#include <ofxgrip/core/Curve.hpp>
#include <ofxgrip/core/Gradient.hpp>
#include <ofxgrip/core/Histogram.hpp>
#include <ofxgrip/core/Overlay.hpp>
#include <ofxgrip/core/Path.hpp>
#include <ofxgrip/core/ViewContent.hpp>
namespace opengrip {
inline namespace v0 {
namespace tools = ::ofxgrip;
}
}
#else
#error "Define the host this build is for: OPENGRIP_HOST_OFX. The build function does it."
#endif

namespace opengrip {
inline namespace v0 {

// Values of parameters
using Path = tools::PathData;
using Curves = tools::CurveSet;
using CurveChannel = tools::CurveChannel;
using Gradient = tools::GradientData;
using Levels = tools::HistogramLevels;
// Parts over the image
using OverlayPart = tools::OverlayPart;
using AngleDialPart = tools::AngleDialPart;
using OverlayGeometry = tools::OverlayGeometry;
using OverlayModifiers = tools::OverlayModifiers;
// Views, and drawing for both
using View = tools::ViewContent;
using ViewMouse = tools::ViewMouse;
using ViewMenuItem = tools::ViewMenuItem;
using DrawKit = tools::DrawKit;
using DrawColor = tools::OverlayColor;
using DrawColorRole = tools::OverlayColorRole;
using DrawTextAlign = tools::OverlayTextAlign;
/*! The point in the functions of a part and a view. It converts to and from `Point`. */
using CanvasPoint = tools::Point2D;

}  // namespace v0
}  // namespace opengrip
