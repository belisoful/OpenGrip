// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// The windows of the effect in Controls.cpp, in OfxGrip's mini host. The adapter is linked in, so the test can stand in for
// the platform: it holds the views and sends their events. No window opens.
#include "../Check.hpp"

#include "ControlWindows.hpp"

#include <ofxgrip/core/CurveSetEditor.hpp>
#include <ofxgrip/core/GradientEditor.hpp>
#include <ofxgrip/core/HistogramEditor.hpp>
#include <ofxgrip/minihost/MiniHost.hpp>
#include <ofxgrip/minihost/ParamImpl.hpp>

#include "ofxImageEffect.h"

#include <chrono>
#include <cmath>
#include <thread>

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif

using namespace ofxgrip;
using namespace ofxgrip::minihost;

extern "C" OfxPlugin* OfxGetPlugin(int nth);
extern "C" int OfxGetNumberOfPlugins(void);

namespace {

/*! What the platform holds of a window. */
struct Shown {
	WindowRequest request;
	std::function<void()> closed;
	std::shared_ptr<ViewContent> view;
	int shows{0};
	int redraws{0};
};
/*! The open windows by their titles. */
std::map<std::string, std::shared_ptr<Shown>> windows;
bool refusesWindows = false;

class FakeWindow final : public NativeWindow {
public:
	FakeWindow(const WindowRequest& request, std::function<void()> closed) : shown_(std::make_shared<Shown>())
	{
		shown_->request = request;
		shown_->closed = std::move(closed);
		windows[request.title] = shown_;
	}
	~FakeWindow() override { windows.erase(shown_->request.title); }
	void show() override { ++shown_->shows; }
	void* parentView() const noexcept override { return nullptr; }
	void setContent(NativeView view) override
	{
		shown_->view = std::static_pointer_cast<ViewContent>(view);
		shown_->view->invalidate = [shown = std::weak_ptr(shown_)] {
			if (const auto one = shown.lock()) {
				++one->redraws;
			}
		};
	}

private:
	std::shared_ptr<Shown> shown_;
};

void usePlatform()
{
	setNativeWindowFactory([](const WindowRequest& request, std::function<void()> closed) -> std::unique_ptr<NativeWindow> { return refusesWindows ? nullptr : std::make_unique<FakeWindow>(request, std::move(closed)); });
	opengrip::ofx::setNativeViewMaker([](const std::shared_ptr<ViewContent>& content, const WindowSize& size) -> NativeView {
		content->setSize(size);
		return content;
	});
}

std::shared_ptr<Shown> window(const std::string& control)
{
	const auto found = windows.find(control + ": Controls (OpenGrip)");
	return found != windows.end() ? found->second : nullptr;
}

/*! The effect in a host. */
class Rig {
public:
	explicit Rig(HostOptions options = HostOptions::spec(), std::string page = {}) : host(std::move(options)), page_(std::move(page))
	{
		CHECK(OfxGetNumberOfPlugins() == 1);
		CHECK(host.load(OfxGetPlugin(0)) == kOfxStatOK);
		CHECK(host.describe() == kOfxStatOK);
		CHECK(host.contextProblems().empty());
	}
	~Rig()
	{
		instance.reset();
		host.unload();
	}
	std::unique_ptr<Instance> make(const std::function<void(minihost::ParamSet&)>& restore = {})
	{
		std::unique_ptr<Instance> made = host.createInstance(kOfxImageEffectContextFilter, Project{64, 48, 1, 24, 0, 9}, page_, restore);
		made->setInput("Source", makeRampImage(64, 48, BitDepth::Float));
		CHECK(made->render(RenderRequest{}).ok());
		static_cast<void>(made->prepareToSave());
		return made;
	}
	MiniHost host;
	std::unique_ptr<Instance> instance;

private:
	std::string page_;
};

/*! A value of the library's as the host holds it. */
template <typename Data>
Data held(const Instance& instance, const std::string& name)
{
	Data data;
	CHECK(Data::fromText(stringValue(instance, name), data).ok());
	return data;
}

double changesOf(const Instance& instance)
{
	return numericValue(instance, "changes")[0];
}

void press(Instance& instance, const std::string& button)
{
	CHECK(instance.instanceChanged(button) == kOfxStatOK);
}

void drag(ViewContent& view, Point2D from, Point2D to, int steps = 3)
{
	view.mouseDown({from, {}, 1});
	for (int i = 1; i <= steps; ++i) {
		const double t = static_cast<double>(i) / steps;
		view.mouseDragged({{from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t}, {}, 1});
	}
	view.mouseUp({to, {}, 1});
}

/*! What a view draws. */
std::string textOf(ViewContent& view)
{
	RecordingDrawKit kit;
	view.draw(kit);
	std::string text;
	for (const DrawRecord& record : kit.records) {
		text += record.text;
	}
	return text;
}

void editors()
{
	Rig rig;
	rig.instance = rig.make();
	Instance& one = *rig.instance;
	CHECK(windows.empty());
	// Only the buttons show.
	CHECK(one.param("opengrip_edit_plain") == nullptr);

	press(one, "opengrip_edit_curves");
	std::shared_ptr<Shown> curves = window("Curves");
	CHECK(curves != nullptr && curves->shows == 1);
	CHECK(curves->request.maximumSize && curves->request.maximumSize->width > curves->request.size.width);
	press(one, "opengrip_edit_curves");
	CHECK(windows.size() == 1 && curves->shows == 2);

	// A press adds a point, and the drag moves it. The host holds each step, in one undo step.
	const std::size_t before = one.editNames().size();
	const WindowSize size = curves->view->size();
	const Point2D start{size.width * 0.5, size.height * 0.7};
	curves->view->mouseDown({start, {}, 1});
	const CurveSet pressed = held<CurveSet>(one, "curves");
	CHECK(pressed.curve("tone") != nullptr && pressed.curve("tone")->points().size() == 3);
	CHECK(one.editDepth() == 1);
	curves->view->mouseDragged({{start.x, start.y + 20}, {}, 1});
	CHECK(one.editDepth() == 1);
	CHECK(!(held<CurveSet>(one, "curves") == pressed));
	curves->view->mouseUp({{start.x, start.y + 20}, {}, 1});
	CHECK(one.editDepth() == 0);
	const CurveSet dragged = held<CurveSet>(one, "curves");
	CHECK(changesOf(one) >= 2);
	CHECK(one.editNames().size() > before);
	CHECK(curves->redraws > 0);

	// The editor's own undo, and a value that comes from the host.
	const double changes = changesOf(one);
	OverlayModifiers undo;
	undo.set(kOverlayMacConvention ? OverlayModifier::Command : OverlayModifier::Control);
	CHECK(curves->view->keyDown('z', undo));
	CHECK(held<CurveSet>(one, "curves").curve("tone") == nullptr);
	CHECK(changesOf(one) == changes + 1);
	CHECK(one.editDepth() == 0);
	one.setStringParam("curves", dragged.toText());
	CHECK(one.instanceChanged("curves") == kOfxStatOK);
	curves->view->mouseDown({{size.width * 0.5, size.height * 0.1}, {}, 1});
	curves->view->mouseUp({{size.width * 0.5, size.height * 0.1}, {}, 1});
	const CurveSet both = held<CurveSet>(one, "curves");
	CHECK(both.curve("tone") != nullptr && *both.curve("tone") == *dragged.curve("tone"));
	CHECK(both.curve("other") != nullptr);

	// A gradient starts from black to white, and its picture follows.
	press(one, "opengrip_edit_gradient");
	const std::shared_ptr<Shown> gradient = window("Gradient");
	CHECK(gradient != nullptr);
	CHECK(held<GradientData>(one, "gradient") == GradientData::blackToWhite());
	GradientEditor like;
	like.setSize(gradient->view->size());
	const RectD ramp = like.rampBounds();
	drag(*gradient->view, {ramp.x1 + ramp.width() * 0.25, ramp.y1 + 3}, {ramp.x1 + ramp.width() * 0.5, ramp.y1 + 3});
	const GradientData stops = held<GradientData>(one, "gradient");
	CHECK(stops.stops().size() == 3 && std::abs(stops.stops()[1].location - 0.5) < 0.02 && std::abs(stops.stops()[1].color.r - 0.25) < 0.02);

	press(one, "opengrip_edit_levels");
	const std::shared_ptr<Shown> levels = window("Levels");
	CHECK(levels != nullptr && windows.size() == 3);
	HistogramEditor marks;
	marks.setSize(levels->view->size());
	const Point2D black = marks.markerPosition(HistogramLevel::BlackIn);
	drag(*levels->view, black, {black.x + marks.graphBounds().width() * 0.25, black.y});
	CHECK(std::abs(held<HistogramLevels>(one, "levels").channel(HistogramChannel::RGB).blackIn - 0.25) < 0.02);
	CHECK(one.editDepth() == 0);

	// The user closes a window, and a click opens it with the same value.
	const std::shared_ptr<ViewContent> former = curves->view;
	std::exchange(curves->closed, nullptr)();
	CHECK(window("Curves") == nullptr && windows.size() == 2);
	former->mouseDown({start, {}, 1});
	former->mouseUp({start, {}, 1});
	CHECK(held<CurveSet>(one, "curves") == both);
	CHECK(textOf(*former).empty());
	press(one, "opengrip_edit_curves");
	CHECK(window("Curves") != nullptr);

	// A disabled control has no window.
	one.setParam("useGradient", {0});
	CHECK(one.instanceChanged("useGradient") == kOfxStatOK);
	CHECK(window("Gradient") == nullptr);
	CHECK(one.param("opengrip_edit_gradient")->props().getInt(kOfxParamPropEnabled, 1) == 0);
	CHECK(one.param("gradient")->props().getInt(kOfxParamPropSecret, 0) == 1);

	// The windows end with the effect, also in the middle of a drag, and what the platform still holds does nothing.
	const std::shared_ptr<Shown> last = window("Curves");
	const std::shared_ptr<ViewContent> view = last->view;
	view->mouseDown({start, {}, 1});
	rig.instance.reset();
	CHECK(windows.empty());
	view->mouseDragged({{start.x, start.y + 9}, {}, 1});
	view->mouseUp({start, {}, 1});
	CHECK(view->menu(start).empty());
}

void views()
{
	Rig rig;
	rig.instance = rig.make();
	Instance& one = *rig.instance;
	press(one, "opengrip_edit_spot");
	const std::shared_ptr<Shown> spot = window("Spot");
	CHECK(spot != nullptr && spot->request.size == WindowSize{200, 160});
	press(one, "count");
	const std::shared_ptr<Shown> count = window("Count");
	CHECK(count != nullptr);
	CHECK(textOf(*count->view) == "0 presses, 0 changes, frame 0");

	// The other window follows what a view writes, and what its write changes.
	const std::string empty = stringValue(one, "spot");
	const int redraws = count->redraws;
	drag(*spot->view, {20, 20}, {150, 120});
	CHECK(stringValue(one, "spot") != empty);
	CHECK(one.editDepth() == 0);
	CHECK(count->redraws > redraws);
	CHECK(textOf(*count->view) == "0 presses, 4 changes, frame 0");
	CHECK(one.param("opengrip_edit_spot")->props().getString(kOfxPropLabel) == "Spot (moved)");

	// Saved data.
	drag(*count->view, {5, 5}, {5, 5}, 1);
	one.setCurrentTime(4);
	CHECK(textOf(*count->view) == "1 presses, 4 changes, frame 4");

	// The menu acts later, and a failure stays inside.
	std::vector<ViewMenuItem> menu = spot->view->menu({3, 3});
	CHECK(menu.size() == 2);
	menu[1].action();
	menu[0].action();
	CHECK(stringValue(one, "spot") == empty);
	CHECK(one.param("opengrip_edit_spot")->props().getString(kOfxPropLabel) == "Spot");
	const std::function<void()> late = menu[0].action;

	// Another instance has windows and values of its own.
	static_cast<void>(one.prepareToSave());
	const std::unique_ptr<Instance> two = rig.make([&](minihost::ParamSet& params) { one.copySavedTo(params); });
	windows.clear();
	press(*two, "count");
	CHECK(textOf(*window("Count")->view) == "1 presses, 5 changes, frame 0");
	drag(*window("Count")->view, {5, 5}, {5, 5}, 1);
	CHECK(textOf(*window("Count")->view) == "2 presses, 5 changes, frame 0");
	CHECK(textOf(*count->view) == "1 presses, 5 changes, frame 4");
	rig.instance.reset();
	late();
	CHECK(textOf(*count->view).empty());
}

#if defined(__APPLE__)
/*! A posted change comes from another thread, and the windows follow on theirs. */
void otherThreads()
{
	Rig rig;
	rig.instance = rig.make();
	Instance& one = *rig.instance;
	press(one, "count");
	press(one, "opengrip_edit_curves");
	const std::shared_ptr<Shown> count = window("Count");
	const int redraws = count->redraws;
	press(one, "later");
	for (int i = 0; i < 200 && (count->redraws == redraws || window("Curves") != nullptr); ++i) {
		CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, true);
	}
	CHECK(changesOf(one) == 100);
	CHECK(count->redraws > redraws);
	// `refresh` disabled the editor on the posting thread.
	CHECK(window("Curves") == nullptr);
	CHECK(textOf(*count->view) == "0 presses, 100 changes, frame 0");

	// The effect can end before the windows have followed.
	press(one, "later");
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
	rig.instance.reset();
	CHECK(windows.empty());
	CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
}
#endif

/*! Resolve's pages: an edit in a window is in the saved project, and the Color page takes it too. */
void resolve()
{
	for (const char* page : {"Edit", "Color", "Fusion"}) {
		Rig rig(HostOptions::resolve21(), page);
		rig.instance = rig.make();
		Instance& one = *rig.instance;
		press(one, "opengrip_edit_curves");
		press(one, "count");
		CHECK(windows.size() == 2);
		const WindowSize size = window("Curves")->view->size();
		drag(*window("Curves")->view, {size.width * 0.5, size.height * 0.7}, {size.width * 0.5, size.height * 0.8});
		drag(*window("Count")->view, {5, 5}, {5, 5}, 1);
		const CurveSet set = held<CurveSet>(one, "curves");
		CHECK(set.curve("tone") != nullptr);
		const std::string shown = textOf(*window("Count")->view);
		CHECK(shown.starts_with("1 presses"));
		CHECK(one.render(RenderRequest{}).ok());
		static_cast<void>(one.prepareToSave());
		const std::unique_ptr<Instance> reopened = rig.make([&](minihost::ParamSet& params) { one.copySavedTo(params); });
		CHECK(held<CurveSet>(*reopened, "curves") == set);
		windows.clear();
		press(*reopened, "count");
		CHECK(textOf(*window("Count")->view) == shown);
	}
}

/*! A host without windows says so, and the effect goes on. */
void withoutWindows()
{
	Rig rig;
	rig.instance = rig.make();
	refusesWindows = true;
	CHECK(rig.instance->instanceChanged("opengrip_edit_curves") != kOfxStatOK);
	refusesWindows = false;
	CHECK(!rig.instance->messages().empty());
	CHECK(windows.empty());
	CHECK(rig.instance->render(RenderRequest{}).ok());
	press(*rig.instance, "opengrip_edit_curves");
	CHECK(windows.size() == 1);
}

}  // namespace

int main()
{
	usePlatform();
	editors();
	views();
#if defined(__APPLE__)
	otherThreads();
#endif
	resolve();
	withoutWindows();
	CHECK(windows.empty());
	return check::result("windows");
}
