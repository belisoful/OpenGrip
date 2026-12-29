// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// The trial on After Effects and Premiere Pro: AEGrip itself. FxGrip's AEGrip adapter offers the same headers, so
// the trial on Final Cut Pro and Motion includes this file too.
#pragma once

#include <aegrip/ae/bridge/EntryPoint.hpp>
#include <aegrip/ae/effect/Effect.hpp>
#include <aegrip/ae/effect/FrameKernel.hpp>
#include <aegrip/ae/effect/InstanceState.hpp>
#include <aegrip/ae/features/Analysis.hpp>
#include <aegrip/ae/ui/EffectControl.hpp>
#include <aegrip/ae/ui/ValueControls.hpp>
#include <aegrip/core/FrameData.hpp>
#include <aegrip/core/Overlay.hpp>
#include <aegrip/core/TextImage.hpp>

namespace opengrip {
namespace base = ::aegrip;
}

#define OPENGRIP_HOST_EFFECT(HostClass) AEGRIP_EFFECT(HostClass)
#define OPENGRIP_DECLARE_KERNEL(Name) AEGRIP_DECLARE_KERNEL(Name)
#define OPENGRIP_KERNEL(Name) AEGRIP_KERNEL(Name)
