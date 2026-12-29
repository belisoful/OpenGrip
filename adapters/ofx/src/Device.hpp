// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  Device.hpp
	@brief A frame of the host as the operations of a render see it.
*/
#pragma once

#include "AppliedEffect.hpp"

#include <opengrip/detail/memory.hpp>

#include <ofxgrip/core/ColorGamut.hpp>
#include <ofxgrip/core/PixelF.hpp>
#include <ofxgrip/ofx/effect/RenderStage.hpp>

namespace opengrip {
inline namespace v0 {
namespace ofx {

/*! The form of the pixels that the effect computes with. */
struct PixelForm {
	/*! Color that is not multiplied by alpha. */
	bool straight{false};
	/*! From the host's color to the effect's, and back. */
	std::optional<grip::ColorConversion> in, out;
	static PixelForm of(const AppliedEffect& effect, const grip::RenderSnapshot& snapshot);
};

/*! The grid of a host's image. Its pixel (0, 0) is the host's. */
detail::Grid gridOf(const grip::ImageDesc& desc, const Stage& stage, const grip::Point2D& renderScale);
/*! The part of a host's image that covers `area`, or all of it. It points at the host's pixels where they have the form
    already, and `owner` keeps them. */
Image imageOf(const grip::ImageView& view, const Stage& stage, const PixelForm& form, const std::optional<Rect>& area, std::shared_ptr<const void> owner);

class FrameDevice final : public detail::MemoryDevice {
public:
	FrameDevice(const AppliedEffect& effect, grip::RenderFrame& frame, const Stage& stage, const detail::Plan& plan);

	const detail::Grid& grid() const override { return grid_; }
	bool cancelled() const override { return frame_.abortRequested(); }
	Image image(Input input) const override;
	Rect whole(Input input) const override;
	Error forEachRow(const Row& work) const override;
	Error run(const Kernel& kernel, const KernelRun& run) const override;
	Error copy(Input input) const override;
	Error over(Input input, const Picture& picture, Point center) const override;
	Error place(Input input, const std::array<Point, 4>& to, double opacity) const override;
	Error dissolve(Input from, Input to, double amount) const override;
	/*! Brings the output into the host's form. It runs after the effect. */
	Error finish() const;

private:
	/*! The frame that the plan names for an input, or null. */
	const grip::InputImage* find(Input input) const;
	/*! The same for a stage or a kernel, in the effect's alpha or multiplied by it. */
	Error stageInput(Input input, bool straight, grip::KernelImage& image) const;
	/*! Divides the output after a stage that drew color times alpha. */
	Error divideOutput() const;
	/*! Nothing, or why a stage cannot draw. */
	Error stageProblem() const;
	const AppliedEffect& effect_;
	grip::RenderFrame& frame_;
	const Stage& stage_;
	const detail::Plan& plan_;
	PixelForm form_;
	detail::Grid grid_;
	mutable std::mutex mutex_;
	mutable std::map<Input, Image> images_;
};

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
