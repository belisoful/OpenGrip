// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// The trial on OpenFX hosts: OfxGrip's AEGrip adapter.
#pragma once

#include <ofxgrip/adapters/aegrip/Effect.hpp>
#include <ofxgrip/adapters/aegrip/EffectControl.hpp>
#include <ofxgrip/adapters/aegrip/EntryPoint.hpp>
#include <ofxgrip/adapters/aegrip/FrameKernel.hpp>
#include <ofxgrip/adapters/aegrip/InstanceState.hpp>
#include <ofxgrip/adapters/aegrip/ValueControls.hpp>
#include <ofxgrip/adapters/aegrip/features/Analysis.hpp>
#include <ofxgrip/core/FrameData.hpp>
#include <ofxgrip/core/Overlay.hpp>
#include <ofxgrip/core/TextImage.hpp>

namespace opengrip {
namespace base = ::ofxgrip::aegrip;
}

#define OPENGRIP_HOST_EFFECT(HostClass) OFXGRIP_AEGRIP_EFFECT(HostClass, HostClass::openfxIdentifier())
#define OPENGRIP_DECLARE_KERNEL(Name) OFXGRIP_DECLARE_KERNEL(Name)
#define OPENGRIP_KERNEL(Name) OFXGRIP_KERNEL(Name)
