// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  Plugin.hpp
	@brief One effect of a bundle, as OpenFX describes it.
*/
#pragma once

#include "Conversions.hpp"

#include <ofxgrip/ofx/archetypes/KernelProgram.hpp>

namespace opengrip {
inline namespace v0 {
namespace ofx {

/*! The effect with what the bundle holds for it once. It lives as long as the bundle. */
class Plugin {
public:
	Plugin(std::unique_ptr<Effect> effect, const std::string& product);

	const detail::EffectModel& model() const { return model_; }
	const std::string& identifier() const { return identifier_; }
	/*! Null for a kernel that `setup` does not name. */
	const grip::KernelPrograms* programs(const Kernel& kernel) const;

	void describe(grip::EffectDescriptor& effect) const;
	void describeInContext(grip::ContextDescriptor& context) const;

	/*! The clip that an input is read from: 0 is the effect's own, and the other numbers are image parameters. */
	std::string clipOf(ParameterId from, grip::EffectKind context) const;
	bool hasOwnInput() const { return model_.descriptor().kind != EffectKind::Generator; }

private:
	detail::EffectModel model_;
	std::string identifier_;
	std::map<const Kernel*, std::unique_ptr<const grip::KernelPrograms>> programs_;
};

/*! Every effect of the bundle. The first call makes them. */
const std::vector<std::unique_ptr<Plugin>>& plugins(const std::string& product);
/*! Registers them with the host library. */
void registerPlugins(const std::string& product);

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
