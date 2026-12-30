// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Drives the fixtures in OfxGrip's mini host. Usage: test_adapter <bundle> <bundle of the older release>
#include "../Check.hpp"

#include <ofxgrip/core/PixelF.hpp>
#include <ofxgrip/minihost/BundleLoader.hpp>
#include <ofxgrip/minihost/CudaDevice.hpp>
#include <ofxgrip/minihost/MiniHost.hpp>
#if defined(OFXGRIP_HAS_OPENCL)
#include <ofxgrip/gpu/OpenCLBackend.hpp>
#endif

#include "ofxGPURender.h"
#include "ofxImageEffect.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <iostream>
#include <iterator>
#include <map>
#include <thread>
#include <vector>

using namespace ofxgrip;
using namespace ofxgrip::minihost;

namespace {

constexpr int kWidth = 64;
constexpr int kHeight = 48;

const char* nameOf(GpuApi gpu)
{
	return gpu == GpuApi::Metal ? "Metal" : (gpu == GpuApi::Cuda ? "CUDA" : "OpenCL");
}

/*! What this machine can render with. */
const std::vector<GpuApi>& devices()
{
	static const std::vector<GpuApi> all = [] {
		std::vector<GpuApi> found;
#if defined(__APPLE__)
		found.push_back(GpuApi::Metal);
#else
		if (CudaDevice::systemDefault()) {
			found.push_back(GpuApi::Cuda);
		}
#endif
#if defined(OFXGRIP_HAS_OPENCL)
		if (opencl::OpenCLContext::systemDefault()) {
			found.push_back(GpuApi::OpenCL);
		}
#endif
		return found;
	}();
	return all;
}

/*! A bundle with one of its effects in a host. */
class Loaded {
public:
	Loaded(const std::string& path, const std::string& effect, HostOptions options = everyDevice())
	{
		CHECK(bundle_.open(path).ok());
		host = std::make_unique<MiniHost>(std::move(options));
		bundle_.setHost(host->ofxHost());
		for (int i = 0; i < bundle_.pluginCount(); ++i) {
			if (std::string_view(bundle_.plugin(i)->pluginIdentifier) == "org.opengrip.fixtures." + effect) {
				CHECK(host->load(bundle_.plugin(i), path) == kOfxStatOK);
				CHECK(host->describe() == kOfxStatOK);
				for (const std::string& problem : host->contextProblems()) {
					std::cerr << effect << ": " << problem << '\n';
					++check::failures;
				}
				return;
			}
		}
		std::cerr << "The bundle has no effect " << effect << '\n';
		++check::failures;
	}
	~Loaded() { host->unload(); }
	static HostOptions everyDevice()
	{
		HostOptions options = HostOptions::spec();
#if defined(__APPLE__)
		options.metalRenderSupported = true;
#else
		options.cudaRenderSupported = true;
#endif
		options.openCLRenderSupported = true;
		return options;
	}
	/*! Whether the effect tells the host that it renders on a device. */
	bool rendersOn(GpuApi gpu) const
	{
		const char* property = gpu == GpuApi::Metal ? kOfxImageEffectPropMetalRenderSupported : (gpu == GpuApi::Cuda ? kOfxImageEffectPropCudaRenderSupported : kOfxImageEffectPropOpenCLRenderSupported);
		return host->descriptorProps()->getString(property, "false") == "true";
	}
	std::unique_ptr<Instance> instance(const Project& project = {kWidth, kHeight, 1, 24, 0, 9}, const std::string& page = {}, const std::function<void(ParamSet&)>& restore = {}, const char* context = kOfxImageEffectContextFilter)
	{
		return host->createInstance(context, project, page, restore);
	}
	std::unique_ptr<MiniHost> host;

private:
	Bundle bundle_;
};

template <typename Color>
std::shared_ptr<ImageBuffer> picture(const RectI& bounds, const Color& color, double aspect = 1)
{
	ImageDesc desc;
	desc.bounds = bounds;
	desc.regionOfDefinition = bounds;
	desc.pixelAspect = aspect;
	auto image = std::make_shared<ImageBuffer>(desc);
	for (int y = bounds.y1; y < bounds.y2; ++y) {
		for (int x = bounds.x1; x < bounds.x2; ++x) {
			writePixel(image->view(), x, y, color(x, y));
		}
	}
	return image;
}

/*! Color times alpha. */
/*! The image in another depth. */
std::shared_ptr<ImageBuffer> convertedCopy(const std::shared_ptr<ImageBuffer>& from, BitDepth depth)
{
	ImageDesc desc = from->desc();
	desc.depth = depth;
	auto image = std::make_shared<ImageBuffer>(desc);
	for (int y = desc.bounds.y1; y < desc.bounds.y2; ++y) {
		for (int x = desc.bounds.x1; x < desc.bounds.x2; ++x) {
			writePixel(image->view(), x, y, readPixel(from->view(), x, y));
		}
	}
	return image;
}

PixelF first(int x, int y)
{
	const float a = 0.25f + 0.75f * static_cast<float>(y) / kHeight;
	return {a * static_cast<float>(x) / kWidth, a * static_cast<float>(y) / kHeight, a * 0.5f, a};
}
PixelF second(int x, int y)
{
	const float a = 1 - 0.5f * static_cast<float>(x) / kWidth;
	return {a * 0.25f, a * static_cast<float>(x) / kWidth, a * static_cast<float>(y) / kHeight, a};
}

float difference(const PixelF& a, const PixelF& b)
{
	return std::max({std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b), std::abs(a.a - b.a)});
}

float difference(const RenderResult& a, const RenderResult& b)
{
	const ImageView first = a.image.view();
	const ImageView second = b.image.view();
	if (!(first.desc.bounds == second.desc.bounds)) {
		return 1000;
	}
	float most = 0;
	for (int y = first.desc.bounds.y1; y < first.desc.bounds.y2; ++y) {
		for (int x = first.desc.bounds.x1; x < first.desc.bounds.x2; ++x) {
			const float d = difference(readPixel(first, x, y), readPixel(second, x, y));
			most = std::isnan(d) ? 1000 : std::max(most, d);
		}
	}
	return most;
}

RenderResult render(Instance& instance, GpuApi gpu = GpuApi::None, Time time = 0, BitDepth depth = BitDepth::Float)
{
	RenderRequest request;
	request.depth = depth;
	request.time = time;
	request.gpu = gpu;
	request.tileSize = gpu == GpuApi::None ? 16 : 0;
	request.threads = gpu == GpuApi::None ? 4 : 1;
	instance.setCurrentTime(time);
	return instance.render(request);
}

void expect(const char* what, float difference, float allowed)
{
	if (!(difference <= allowed)) {
		std::cerr << what << " differs by " << difference << ", " << allowed << " is allowed\n";
		++check::failures;
	}
}

/*! The largest difference from memory on each device. */
std::map<GpuApi, float> largest;

/*! Compares a render on a device with the one in memory. */
void onDevice(Instance& instance, GpuApi device, const std::string& name, const RenderResult& memory)
{
	const RenderResult gpu = render(instance, device);
	if (name.starts_with("pixels")) {
		// The host has no way to give the pixels of a GPU frame.
		CHECK(!gpu.ok());
		CHECK(!instance.persistentMessage().empty());
		return;
	}
	CHECK(gpu.ok() && gpu.gpu == device);
	const float most = difference(memory, gpu);
	largest[device] = std::max(largest[device], most);
	expect((name + " on " + nameOf(device)).c_str(), most, name.starts_with("place") ? 4e-3f : 1e-3f);
}

/*! An effect whose kernel has a build for every device renders on every one. */
void everywhere(const std::string& path)
{
	Loaded loaded(path, "everywhere");
	const std::unique_ptr<Instance> instance = loaded.instance();
	const RectI all{0, 0, kWidth, kHeight};
	instance->setInput("Source", picture(all, first));
	instance->setInput("second", picture(all, second));
	instance->setParam("center", {20, 30});
	const char* names[] = {"copy", "over", "place", "dissolve", "pixels", "trail"};
	for (int mode = 0; mode < 6; ++mode) {
		instance->setParam("mode", {static_cast<double>(mode)});
		const RenderResult memory = render(*instance);
		CHECK(memory.ok());
		for (const GpuApi device : devices()) {
			CHECK(loaded.rendersOn(device));
			onDevice(*instance, device, names[mode] + std::string(" of the effect for every device"), memory);
		}
		if (mode == 5) {
			// Half of the stamp covers half of the ramp's middle color.
			const PixelF middle = readPixel(memory.image.view(), 18, 30);
			expect("the stamp over the trail", difference(middle, {0.5f + 0.5f * 0.4375f, 0.375f, 0.25f, 1}), 1e-3f);
			expect("the disk beside the stamp", difference(readPixel(memory.image.view(), 18, 33), {0.4375f, 0.25f, 0.5f, 1}), 1e-3f);
			// At half size the stamp keeps its pixels around the same place.
			RenderRequest half;
			half.renderScale = {0.5, 0.5};
			instance->setInput("Source", picture({0, 0, kWidth / 2, kHeight / 2}, first));
			instance->setInput("second", picture({0, 0, kWidth / 2, kHeight / 2}, second));
			for (int device = -1; device < static_cast<int>(devices().size()); ++device) {
				half.gpu = device < 0 ? GpuApi::None : devices()[static_cast<std::size_t>(device)];
				const RenderResult small = instance->render(half);
				CHECK(small.ok() && small.gpu == half.gpu);
				expect("the stamp at half size", difference(readPixel(small.image.view(), 8, 15), {0.5f + 0.5f * 0.4375f, 0.375f, 0.25f, 1}), 1e-3f);
				expect("the disk at half size", difference(readPixel(small.image.view(), 11, 15), {0.4375f, 0.25f, 0.5f, 1}), 1e-3f);
			}
		}
	}
}

void operations(const std::string& path)
{
	Loaded premultiplied(path, "operations");
	Loaded straight(path, "straight");
	const std::unique_ptr<Instance> a = premultiplied.instance();
	const std::unique_ptr<Instance> b = straight.instance();
	const RectI all{0, 0, kWidth, kHeight};
	const char* names[] = {"copy", "over", "place", "dissolve", "pixels", "spot", "blur", "same"};
	for (Instance* one : {a.get(), b.get()}) {
		one->setInput("Source", picture(all, first));
		one->setInput("second", picture(all, second));
		one->setParam("center", {20, 30});
	}
	for (int mode = 0; mode < 8; ++mode) {
		const std::string name = names[mode];
		a->setParam("mode", {static_cast<double>(mode)});
		b->setParam("mode", {static_cast<double>(mode)});
		const RenderResult memory = render(*a);
		const RenderResult divided = render(*b);
		CHECK(memory.ok() && divided.ok());
		CHECK(memory.wasIdentity == (name == "same"));
		if (name == "same") {
			CHECK(memory.identityClip == "second" && divided.identityClip == "second");
			continue;
		}
		CHECK(memory.tileCount > 1);
		for (const auto& [depth, step] : {std::pair(BitDepth::Half, 1e-3f), std::pair(BitDepth::UInt16, 1e-4f), std::pair(BitDepth::UInt8, 5e-3f)}) {
			const RenderResult rounded = render(*a, GpuApi::None, 0, depth);
			CHECK(rounded.ok() && rounded.image.desc().depth == depth);
			expect((name + " in another depth").c_str(), difference(memory, rounded), step);
		}
		// Half floats keep what lies below 0 and above 1.
		const auto wide = [](int x, int y) {
			const PixelF in = first(x, y);
			return PixelF{in.r * 6, in.g * 3, -in.b, in.a};
		};
		for (const BitDepth depth : {BitDepth::Float, BitDepth::Half}) {
			a->setInput("Source", convertedCopy(picture(all, wide), depth));
			a->setInput("second", convertedCopy(picture(all, wide), depth));
			const RenderResult exact = render(*a);
			CHECK(exact.ok());
			expect((name + " of colors outside 0 to 1").c_str(), difference(exact, render(*a, GpuApi::None, 0, BitDepth::Half)), 8e-3f);
			float least = 0;
			float most = 0;
			for (int y = 0; y < kHeight; ++y) {
				for (int x = 0; x < kWidth; ++x) {
					const PixelF out = readPixel(exact.image.view(), x, y);
					least = std::min({least, out.r, out.g, out.b});
					most = std::max({most, out.r, out.g, out.b});
				}
			}
			expect((name + " keeps the range, which").c_str(), least < 0 && most > 1 ? 0.0f : 1.0f, 0);
		}
		a->setInput("Source", picture(all, first));
		a->setInput("second", picture(all, second));
		// The kernels compute with the colors as they are, so their two kinds of alpha differ.
		if (name != "spot" && name != "blur") {
			expect((name + ", straight and premultiplied in memory,").c_str(), difference(memory, divided), 1e-4f);
		}
		for (const GpuApi device : devices()) {
			// The kernels of these two have no build for OpenCL.
			CHECK(premultiplied.rendersOn(device) == (device != GpuApi::OpenCL) && straight.rendersOn(device) == (device != GpuApi::OpenCL));
			if (device == GpuApi::OpenCL) {
				continue;
			}
			onDevice(*a, device, name, memory);
			onDevice(*b, device, name + ", straight", divided);
		}
	}
	// Without the second image, the own input stands in.
	a->disconnect("second");
	a->setParam("mode", {3});
	const RenderResult alone = render(*a);
	a->setParam("mode", {0});
	expect("a dissolve of one image", difference(alone, render(*a)), 1e-6f);
	a->setParam("mode", {7});
	CHECK(render(*a).identityClip == "Source");
	// The center of the spot keeps its color.
	a->setParam("mode", {5});
	const RenderResult spot = render(*a);
	const PixelF center = readPixel(spot.image.view(), 20, 30);
	const PixelF original = first(20, 30);
	expect("the center of the spot", difference(center, {original.r, original.g * 0.5f, original.b, original.a}), 1e-3f);
}

void placed(const std::string& path)
{
	Loaded loaded(path, "placed");
	Project project{100, 80, 1, 24000.0 / 1001, 100, 109};
	const std::unique_ptr<Instance> instance = loaded.instance(project);
	const RectI region{10, 20, 10 + kWidth, 20 + kHeight};
	instance->setInputSource("Source", [&](Time time) { return picture(region, [&](int x, int) { return PixelF{static_cast<float>(time), static_cast<float>(x), 0, 1}; }); });
	instance->setInput("Source", picture(region, [](int, int) { return PixelF{}; }));
	instance->setInputSource("Source", [&](Time time) { return picture(region, [&](int x, int) { return PixelF{static_cast<float>(time), static_cast<float>(x), 0, 1}; }); });
	instance->setParam("center", {30, 45});

	RectD output;
	CHECK(instance->regionOfDefinition(103, {1, 1}, output) == kOfxStatOK);
	CHECK(output == RectD{6, 16, 78, 72});
	std::map<std::string, std::vector<FrameRange>> frames;
	CHECK(instance->framesNeeded(103, frames) == kOfxStatOK);
	CHECK(frames["Source"].size() == 2);
	bool ahead = false;
	for (const FrameRange& range : frames["Source"]) {
		ahead = ahead || (range.first == 104 && range.last == 104);
	}
	CHECK(ahead);

	CHECK(instance->instanceChanged("fade", 103) == kOfxStatOK);
	CHECK(std::abs(numericValue(*instance, "level", 100)[0]) < 1e-9);
	CHECK(std::abs(numericValue(*instance, "level", 109)[0] - 9) < 1e-9);
	const RenderResult result = render(*instance, GpuApi::None, 103);
	CHECK(result.ok());
	const ImageView view = result.image.view();
	expect("the next frame", difference(readPixel(view, 15, 22), {104, 15, 0, 1}), 1e-4f);
	expect("the time", difference(readPixel(view, 15, 30), {3, 3, 10, 1}), 1e-4f);
	expect("the position", difference(readPixel(view, 15, 50), {5.5f, 30.5f, 20 + 2500, 1}), 1e-3f);

	// The handle stands where the host shows the point, and a drag moves it there.
	CHECK(instance->overlayDraw(103) == kOfxStatOK);
	bool drawn = false;
	for (const DrawCall& call : instance->drawCalls()) {
		for (const Point2D& point : call.points) {
			drawn = drawn || (std::abs(point.x - 30) < 8 && std::abs(point.y - 45) < 8);
		}
	}
	CHECK(drawn);
	CHECK(instance->overlayPenDown({30, 45}, 103) == kOfxStatOK);
	CHECK(instance->overlayPenMotion({40, 50}, 103) == kOfxStatOK);
	CHECK(instance->overlayPenUp({40, 50}, 103) == kOfxStatOK);
	CHECK(numericValue(*instance, "center", 103) == std::vector<double>({40, 50}));
	// The drag is the user's change, which the host does not report.
	CHECK(numericValue(*instance, "moves", 103)[0] >= 1);
	CHECK(instance->editDepth() == 0);
}

/*! The Fusion page never answers what a clip covers while a script changes a locked composition. */
void askedOnlyInRenders(const std::string& path)
{
	for (const bool fusion : {true, false}) {
		Loaded loaded(path, "placed");
		const std::unique_ptr<Instance> instance = loaded.instance({100, 80, 1, 24, 0, 9}, fusion ? "Fusion" : "");
		instance->setInput("Source", picture({10, 20, 10 + kWidth, 20 + kHeight}, [](int, int) { return PixelF{}; }));
		CHECK(render(*instance, GpuApi::None, 3).ok());
		CHECK(!render(*instance, GpuApi::None, std::numeric_limits<double>::quiet_NaN()).ok());
		instance->setInput("Source", picture({30, 25, 30 + kWidth, 25 + kHeight}, [](int, int) { return PixelF{}; }));
		CHECK(instance->instanceChanged("corner", 3) == kOfxStatOK);
		CHECK(numericValue(*instance, "center", 3) == (fusion ? std::vector<double>({10, 20}) : std::vector<double>({30, 25})));
	}
}

void changes(const std::string& path, const std::string& older)
{
	for (const bool resolve : {false, true}) {
		const HostOptions options = resolve ? HostOptions::resolve21() : HostOptions::spec();
		const std::string page = resolve ? "Color" : "";
		Loaded before(older, "changes", options);
		Loaded after(path, "changes", options);
		const RectI all{0, 0, kWidth, kHeight};
		const std::unique_ptr<Instance> old = before.instance({kWidth, kHeight, 1, 24, 0, 9}, page);
		old->setInput("Source", picture(all, first));
		static_cast<void>(render(*old));
		old->setParam("gain", {50});
		CHECK(old->instanceChanged("click") == kOfxStatOK);
		CHECK(old->instanceChanged("click") == kOfxStatOK);
		CHECK(!old->messages().empty() && old->messages().back().find("2 saved, 2 here") != std::string::npos);
		static_cast<void>(render(*old));
		static_cast<void>(old->prepareToSave());

		const auto restore = [&](ParamSet& params) { old->copySavedTo(params); };
		const std::unique_ptr<Instance> one = after.instance({kWidth, kHeight, 1, 24, 0, 9}, page, restore);
		CHECK(one != nullptr);
		one->setInput("Source", picture(all, first));
		const RenderResult upgraded = render(*one);
		CHECK(upgraded.ok());
		expect("the older project", difference(readPixel(upgraded.image.view(), 3, 3), {0.5f, 2, 0.25f, 1}), 1e-5f);
		CHECK(one->instanceChanged("click") == kOfxStatOK);
		CHECK(!one->messages().empty() && one->messages().back().find("3 saved, 1 here") != std::string::npos);
		CHECK(std::abs(numericValue(*one, "gain")[0] - 0.5) < 1e-9);
		CHECK(std::abs(numericValue(*one, "added")[0] - 0.25) < 1e-9);
		expect("the older project after a change", difference(readPixel(render(*one).image.view(), 3, 3), {0.5f, 3, 0.25f, 1}), 1e-5f);

		// A duplicate has the saved data, and objects of its own after its first change.
		static_cast<void>(one->prepareToSave());
		const std::unique_ptr<Instance> two = after.instance({kWidth, kHeight, 1, 24, 0, 9}, page, [&](ParamSet& params) { one->copySavedTo(params); });
		two->setInput("Source", picture(all, first));
		static_cast<void>(render(*two));
		CHECK(two->instanceChanged("click") == kOfxStatOK);
		CHECK(!two->messages().empty() && two->messages().back().find("4 saved, 1 here") != std::string::npos);
		CHECK(one->instanceChanged("click") == kOfxStatOK);
		CHECK(one->messages().back().find("4 saved, 2 here") != std::string::npos);
		CHECK(std::abs(numericValue(*two, "gain")[0] - 0.5) < 1e-9);

		// A change from another thread. Resolve takes it with the user's next one.
		CHECK(one->instanceChanged("later") == kOfxStatOK);
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		CHECK(std::abs(numericValue(*one, "posted")[0] - (resolve ? 0 : 0.75)) < 1e-9);
		CHECK(one->instanceChanged("gain") == kOfxStatOK);
		CHECK(std::abs(numericValue(*one, "posted")[0] - 0.75) < 1e-9);
		CHECK(numericValue(*two, "posted")[0] == 0);

		// A posted change that runs keeps neither the user nor another posted change waiting.
		if (!resolve) {
			CHECK(one->instanceChanged("hold") == kOfxStatOK);
			std::this_thread::sleep_for(std::chrono::milliseconds(150));
			CHECK(one->instanceChanged("gain") == kOfxStatOK);
			std::this_thread::sleep_for(std::chrono::milliseconds(150));
			CHECK(std::abs(numericValue(*one, "posted")[0] - 0.625) < 1e-9);
		}
	}
}

void light(const std::string& path)
{
	Loaded loaded(path, "light");
	const std::unique_ptr<Instance> instance = loaded.instance();
	const PixelF grey{0.8f, 0.4f, 0.1f, 1};
	instance->setInput("Source", picture({0, 0, kWidth, kHeight}, [&](int, int) { return grey; }));
	const auto halved = [](double exponent) {
		const auto one = [&](double v) { return static_cast<float>(std::pow(std::pow(v, exponent) / 2, 1 / exponent)); };
		return PixelF{one(0.8), one(0.4), one(0.1), 1};
	};
	for (const bool kernel : {false, true}) {
		instance->setParam("kernel", {kernel ? 1.0 : 0.0});
		std::vector<GpuApi> all{GpuApi::None};
		if (kernel) {
			std::copy_if(devices().begin(), devices().end(), std::back_inserter(all), [&](GpuApi device) { return loaded.rendersOn(device); });
			CHECK(all.size() == 1 + devices().size() - static_cast<std::size_t>(std::count(devices().begin(), devices().end(), GpuApi::OpenCL)));
		}
		for (const GpuApi gpu : all) {
			const std::string where = std::string(kernel ? " of a kernel" : " of pixels") + (gpu == GpuApi::None ? std::string(" in memory") : std::string(" on ") + nameOf(gpu));
			// Rec. 709 by default, as this host names no space, and linear for a host that shows linear light.
			instance->setParam("space", {0});
			expect(("automatic light" + where).c_str(), difference(readPixel(render(*instance, gpu).image.view(), 9, 9), halved(2.4)), 1e-3f);
			instance->setParam("space", {3});
			expect(("linear light" + where).c_str(), difference(readPixel(render(*instance, gpu).image.view(), 9, 9), halved(1)), 1e-3f);
		}
	}
}

/*! Resolve gives a generator 8 bits unless the effect asks for more (Q-RESOLVE-065). Its button fails. */
void generator(const std::string& path)
{
	Loaded loaded(path, "ramp", HostOptions::resolve21());
	const std::unique_ptr<Instance> instance = loaded.instance({kWidth, kHeight, 1, 24, 0, 9}, {}, {}, kOfxImageEffectContextGenerator);
	instance->clipProps("Output")->setString(kOfxImageEffectPropPixelDepth, kOfxBitDepthByte);
	CHECK(instance->clipPreferences() == kOfxStatOK);
	CHECK(instance->clipProps("Output")->getString(kOfxImageEffectPropPixelDepth) == kOfxBitDepthFloat);
	const RenderResult result = render(*instance);
	expect("a generated color past 1", difference(readPixel(result.image.view(), 40, 9), {5, 5, 5, 1}), 1e-6f);
	// Resolve shows the text of a message, and hides that of an error behind its own (Q-RESOLVE-066).
	static_cast<void>(instance->instanceChanged("refuse"));
	CHECK(instance->messages().size() == 1 && instance->messages().back() == std::string(kOfxMessageMessage) + "|opengrip.error|The ramp has nothing to refuse.");
}

}  // namespace

int main(int argc, char** argv)
{
	if (argc != 3) {
		return 2;
	}
	// A machine without a GPU still passes, so the log names what was compared.
	std::cout << "GPU renders:";
	for (const GpuApi device : devices()) {
		std::cout << ' ' << nameOf(device);
	}
	std::cout << (devices().empty() ? " none\n" : "\n");
	operations(argv[1]);
	everywhere(argv[1]);
	for (const auto& [device, most] : largest) {
		std::cout << "Largest difference from memory on " << nameOf(device) << ": " << most << '\n';
	}
	placed(argv[1]);
	askedOnlyInRenders(argv[1]);
	changes(argv[1], argv[2]);
	light(argv[1]);
	generator(argv[1]);
	return check::result("adapter");
}
