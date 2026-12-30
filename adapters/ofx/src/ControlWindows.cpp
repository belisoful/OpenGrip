// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "ControlWindows.hpp"

#include "Values.hpp"

#include <ofxgrip/core/CurveSetEditor.hpp>
#include <ofxgrip/core/GradientEditor.hpp>
#include <ofxgrip/core/HistogramEditor.hpp>

namespace opengrip {
inline namespace v0 {
namespace ofx {

using detail::ParamSpec;

namespace {

NativeViewMaker viewMaker = nullptr;

/*! The largest window, as a multiple of the smallest. */
constexpr double kGrowth = 3;

/*! A view, and how it takes over a value that changed elsewhere. */
struct Control {
	std::unique_ptr<View> view;
	grip::WindowSize size;
	std::function<void()> load;
};

/*! One of the library's editors on a parameter. */
template <typename Handle, typename Editor>
Control edit(ControlValues& values, const ParamSpec& spec, std::unique_ptr<Editor> made, grip::WindowSize size, const typename Handle::Value& (Editor::*shown)() const noexcept, void (Editor::*show)(const typename Handle::Value&))
{
	const Handle handle{spec.id};
	Editor* editor = made.get();
	// A drag shows in the picture as it goes. Its end repeats the last step.
	editor->onEdit = editor->onCommit = [&values, handle](const typename Handle::Value& value) {
		if (!(values.value(handle) == value)) {
			if (const Error error = values.set(handle, value)) {
				detail::logOnce("An edit in a window was not taken: " + error.message() + " " + error.detail());
			}
		}
	};
	return {std::move(made), size, [&values, handle, editor, shown, show] {
		if (const typename Handle::Value value = values.value(handle); !(value == (editor->*shown)())) {
			(editor->*show)(value);
		}
	}};
}

Control makeControl(const AppliedEffect& effect, const ParamSpec& spec, ControlValues& values)
{
	switch (spec.kind) {
	case ParamKind::CurvesValue: {
		auto editor = std::make_unique<grip::CurveSetEditor>(spec.channels);
		const grip::WindowSize size = editor->preferredSize();
		return edit<CurvesParam>(values, spec, std::move(editor), size, &grip::CurveSetEditor::curves, &grip::CurveSetEditor::setCurves);
	}
	case ParamKind::GradientValue:
		return edit<GradientParam>(values, spec, std::make_unique<grip::GradientEditor>(), {360, 200}, &grip::GradientEditor::gradient, &grip::GradientEditor::setGradient);
	case ParamKind::LevelsValue:
		return edit<LevelsParam>(values, spec, std::make_unique<grip::HistogramEditor>(), {360, 240}, &grip::HistogramEditor::levels, &grip::HistogramEditor::setLevels);
	default:
		return {effect.model().control(spec.id, values), {spec.control->width, spec.control->height}, {}};
	}
}

/*! Stands between the platform's view and the control. The platform can hold it longer than the effect lives. */
class HostedView final : public grip::ViewContent, public std::enable_shared_from_this<HostedView> {
public:
	HostedView(AppliedEffect& effect, const ParamSpec& spec) : effect_(&effect), session_(std::make_unique<ControlSession>(effect)), control_(makeControl(effect, spec, session_->values())) {}
	/*! After the constructor, because the view can ask to be drawn from any thread. */
	void connect()
	{
		if (control_.view == nullptr) {
			return;
		}
		control_.view->invalidate = [weak = weak_from_this()] {
			if (grip::isWindowThread()) {
				if (const std::shared_ptr<HostedView> self = weak.lock()) {
					self->redraw();
				}
			} else {
				grip::postToWindowThread([weak] {
					if (const std::shared_ptr<HostedView> self = weak.lock()) {
						self->redraw();
					}
				});
			}
		};
		follow();
	}
	bool usable() const { return control_.view != nullptr; }
	const grip::WindowSize& preferredSize() const { return control_.size; }

	/*! The values may have changed. */
	void follow()
	{
		if (depth_ > 0 || pressed_) {
			// What the user drags stands until the release.
			return;
		}
		if (control_.load) {
			event([&] { control_.load(); });
		}
		redraw();
	}
	/*! Lets go of the control and the effect, at the latest when the running event ends. */
	void end()
	{
		ended_ = true;
		if (depth_ == 0) {
			drop();
		}
	}

	void draw(grip::DrawKit& kit) override { event([&] { control_.view->draw(kit); }); }
	void mouseDown(const grip::ViewMouse& mouse) override
	{
		pressed_ = true;
		event([&] { control_.view->mouseDown(mouse); });
	}
	void mouseDragged(const grip::ViewMouse& mouse) override { event([&] { control_.view->mouseDragged(mouse); }); }
	void mouseUp(const grip::ViewMouse& mouse) override
	{
		pressed_ = false;
		event([&] { control_.view->mouseUp(mouse); });
		follow();
	}
	void mouseMoved(const grip::ViewMouse& mouse) override { event([&] { control_.view->mouseMoved(mouse); }); }
	void mouseExited() override { event([&] { control_.view->mouseExited(); }); }
	bool scrolled(const grip::Point2D& position, const grip::Point2D& distance) override
	{
		return changing([&] { return control_.view->scrolled(position, distance); });
	}
	bool keyDown(int keySymbol, grip::OverlayModifiers modifiers) override
	{
		return changing([&] { return control_.view->keyDown(keySymbol, modifiers); });
	}
	std::vector<grip::ViewMenuItem> menu(const grip::Point2D& position) override
	{
		std::vector<grip::ViewMenuItem> rows;
		event([&] { rows = control_.view->menu(position); });
		for (grip::ViewMenuItem& row : rows) {
			if (row.action) {
				row.action = [weak = weak_from_this(), action = std::move(row.action)] {
					if (const std::shared_ptr<HostedView> self = weak.lock()) {
						self->event(action);
						self->follow();
					}
				};
			}
		}
		return rows;
	}
	std::string toolTip() const override { return control_.view != nullptr ? control_.view->toolTip() : std::string(); }
	void movedToWindow(bool inWindow) override { event([&] { control_.view->movedToWindow(inWindow); }); }

private:
	/*! Runs one event of the control. */
	void event(const std::function<void()>& work)
	{
		if (control_.view == nullptr || ended_) {
			return;
		}
		// The event can close its own window.
		const std::shared_ptr<HostedView> self = shared_from_this();
		++depth_;
		if (depth_ == 1) {
			session_->moveTo(effect_->host().time().currentTime());
		}
		if (!(control_.view->size() == size())) {
			control_.view->setSize(size());
		}
		if (const Error error = detail::guarded([&] { return work(), Error::none(); })) {
			detail::logOnce("A view failed: " + error.detail());
		}
		if (depth_ == 1 && session_->endEvent(!pressed_)) {
			redraw();
		}
		if (--depth_ == 0 && ended_) {
			drop();
		}
	}
	/*! An event with an answer, which can end in another value than the control shows. */
	bool changing(const std::function<bool()>& work)
	{
		bool answer = false;
		event([&] { answer = work(); });
		follow();
		return answer;
	}
	void drop()
	{
		control_ = {};
		session_ = nullptr;
	}

	AppliedEffect* effect_;
	std::unique_ptr<ControlSession> session_;
	Control control_;
	int depth_{0};
	/*! From a press to its release, whose writes are one undo step. */
	bool pressed_{false};
	bool ended_{false};
};

}  // namespace

class ControlWindows::Window final : public grip::InstanceWindow {
public:
	/*! The control's name comes first, because a narrow window cuts off the end of its title. */
	Window(AppliedEffect& effect, const ParamSpec& spec) : view_(std::make_shared<HostedView>(effect, spec)) { title = spec.name + ": " + effect.model().descriptor().name; }
	~Window()
	{
		view_->end();
		close();
	}

	Error show()
	{
		if (!view_->usable()) {
			return Error::make(ErrorCode::Failed, "The effect has no view for this control.");
		}
		const grip::WindowSize size = view_->preferredSize();
		if (contentView() == nullptr) {
			setContentView((viewMaker != nullptr ? viewMaker : &grip::makeContentView)(view_, size));
			view_->connect();
		}
		if (contentView() == nullptr) {
			return Error::make(ErrorCode::Unsupported, "This host cannot show the effect's window.");
		}
		return present(size, {size.width * kGrowth, size.height * kGrowth});
	}
	void follow() { view_->follow(); }

private:
	std::string effectName() const override { return title; }
	std::shared_ptr<HostedView> view_;
};

ControlWindows::ControlWindows(AppliedEffect& effect) : effect_(effect) {}

ControlWindows::~ControlWindows() = default;

Error ControlWindows::open(const ParamSpec& spec)
{
	if (!grip::isWindowThread()) {
		return Error::make(ErrorCode::Unsupported, "This host cannot show the effect's window.", "The click came on another thread than the host's main one.");
	}
	std::unique_ptr<Window>& window = windows_[spec.id];
	if (window == nullptr) {
		window = std::make_unique<Window>(effect_, spec);
		window->onClosed = [this, id = spec.id] { close(id); };
		any_ = true;
	}
	const Error error = window->show();
	if (error) {
		close(spec.id);
	}
	return error;
}

void ControlWindows::onWindowThread(std::function<void(ControlWindows&)> work)
{
	if (!any_) {
		return;
	}
	if (grip::isWindowThread()) {
		work(*this);
	} else {
		static_cast<void>(grip::postToWindowThread([weak = weak_from_this(), work = std::move(work)] {
			if (const std::shared_ptr<ControlWindows> self = weak.lock()) {
				work(*self);
			}
		}));
	}
}

void ControlWindows::follow()
{
	onWindowThread([](ControlWindows& self) {
		// A view can close a window.
		std::vector<ParameterId> open;
		for (const auto& [id, window] : self.windows_) {
			open.push_back(id);
		}
		for (const ParameterId id : open) {
			if (const auto found = self.windows_.find(id); found != self.windows_.end()) {
				found->second->follow();
			}
		}
	});
}

void ControlWindows::close(ParameterId id)
{
	onWindowThread([id](ControlWindows& self) {
		// The window ends after it left the list, because its end can come back here.
		const auto closing = self.windows_.extract(id);
		self.any_ = !self.windows_.empty();
	});
}

void ControlWindows::closeAll()
{
	const auto closing = std::exchange(windows_, {});
	any_ = false;
}

void setNativeViewMaker(NativeViewMaker maker)
{
	viewMaker = maker;
}

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
