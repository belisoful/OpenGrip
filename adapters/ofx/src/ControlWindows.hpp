// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  ControlWindows.hpp
	@brief The windows of an applied effect: an editor or a view of the effect, each behind its button.
	@discussion OpenFX has no views among the host's controls. The windows' events come on the thread that windows belong
	to, outside any action of the host.
*/
#pragma once

#include "AppliedEffect.hpp"

#include <ofxgrip/core/InstanceWindow.hpp>

namespace opengrip {
inline namespace v0 {
namespace ofx {

class ControlWindows : public std::enable_shared_from_this<ControlWindows> {
public:
	explicit ControlWindows(AppliedEffect& effect);
	~ControlWindows();
	ControlWindows(const ControlWindows&) = delete;
	ControlWindows& operator=(const ControlWindows&) = delete;

	/*! Opens the parameter's window, or brings it to the front. It runs in the click of its button. */
	Error open(const detail::ParamSpec& spec);
	/*! Shows the values as they are now. Any thread. */
	void follow();
	/*! Any thread. */
	void close(ParameterId id);
	/*! The effect ends. Afterwards no view reaches it. */
	void closeAll();

private:
	class Window;
	/*! Runs work on the thread of the windows, now or soon, when any is open. */
	void onWindowThread(std::function<void(ControlWindows&)> work);
	AppliedEffect& effect_;
	std::map<ParameterId, std::unique_ptr<Window>> windows_;
	/*! For the other threads. */
	std::atomic<bool> any_{false};
};

/*! Makes the platform's view of a content. A test puts its own in place, and null restores the platform's. */
using NativeViewMaker = grip::NativeView (*)(const std::shared_ptr<grip::ViewContent>& content, const grip::WindowSize& size);
void setNativeViewMaker(NativeViewMaker maker);

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
