// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  host.hpp
	@brief What the host of an effect can do.
*/
#pragma once

#include <functional>
#include <initializer_list>
#include <set>
#include <string>
#include <utility>

namespace opengrip {
inline namespace v0 {

/*! An effect asks for a capability and never for a host's name. Section 13 of `Docs/API.md` lists what happens
    without each. */
enum class Capability {
	HostTransition,       /*!< The host drives the progress and supplies the second image. */
	Keyframes,            /*!< `setKeys` */
	WritesAnyTime,        /*!< `postChange` runs at once. */
	AnalysisFrames,       /*!< `startAnalysis` */
	AnalysisOtherImages,  /*!< An analysis can read a second image. */
	DisabledState,        /*!< `Panel::enable` */
	ChangedEntries,       /*!< `Panel::entries` */
	PlayheadMoves,        /*!< `Change::movePlayhead` */
	RowViews,             /*!< A view shows among the controls. Elsewhere it has a window. */
	Overlays,
	HostScene,            /*!< The host has a camera and lights. */
	Planes,               /*!< Images beside the color, such as motion. */
	TimelineTimecode,
	ObjectTracking,
};
const char* toString(Capability capability);

namespace detail {

// Not constant: a linker may give equal constants one address.
template <typename T>
inline char kTypeKey = 0;
template <typename T>
const void* typeKey() { return &kTypeKey<T>; }

/*! What an adapter says about its host. */
struct HostFacts {
	std::string name;
	std::string version;
	std::set<Capability> capabilities;
	/*! Gives the extension of a type key, or null. */
	std::function<const void*(const void* type)> extension;
};

}  // namespace detail

class Host {
public:
	explicit Host(detail::HostFacts facts) : facts_(std::move(facts)) {}
	/*! For a text or a log. Code asks for a capability. */
	std::string name() const { return facts_.name; }
	std::string version() const { return facts_.version; }
	bool has(Capability capability) const { return facts_.capabilities.contains(capability); }
	/*! What only one host has, or null. */
	template <typename E>
	const E* extension() const { return facts_.extension ? static_cast<const E*>(facts_.extension(detail::typeKey<E>())) : nullptr; }

private:
	detail::HostFacts facts_;
};

}  // namespace v0
}  // namespace opengrip
