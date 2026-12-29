// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// The entry points of a bundle. opengrip_add_product compiles this file into each product.
#include "Plugin.hpp"

#include <ofxgrip/ofx/effect/PluginRegistry.hpp>

namespace {

void registerProduct()
{
	opengrip::ofx::registerPlugins(OPENGRIP_PRODUCT);
}

}  // namespace

OFXGRIP_BUNDLE(registerProduct)
