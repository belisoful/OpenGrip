// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Renders the cases of one effect in OfxGrip's mini host.
// Usage: trial_ofx <case file> <bundle> <output folder> [original]
#include "Case.hpp"

#include <ofxgrip/minihost/BundleLoader.hpp>
#include <ofxgrip/minihost/MiniHost.hpp>

#include "ofxImageEffect.h"

#include <chrono>
#include <thread>

using namespace ofxgrip;
using namespace ofxgrip::minihost;
using trial::Json;

namespace {

std::shared_ptr<ImageBuffer> paint(const trial::Painter& painter, const RenderRequest& request)
{
	ImageDesc desc;
	desc.bounds = {0, 0, int(trial::kWidth * request.renderScale.x), int(trial::kHeight * request.renderScale.y)};
	desc.regionOfDefinition = desc.bounds;
	desc.depth = request.depth;
	desc.renderScale = request.renderScale;
	desc.premultiplication = Premultiplication::Premultiplied;
	auto image = std::make_shared<ImageBuffer>(desc);
	for (int y = 0; y < desc.bounds.y2; ++y) {
		for (int x = 0; x < desc.bounds.x2; ++x) {
			const trial::Color c = painter((x + 0.5) / request.renderScale.x, (y + 0.5) / request.renderScale.y, int(request.time));
			for (std::size_t i = 0; i < 4; ++i) {
				writeComponent(image->view().pixel(x, y), desc.depth, i, i < 3 ? c[i] * c[3] : c[3]);
			}
		}
	}
	return image;
}

void expect(OfxStatus status, const std::string& what)
{
	if (status != kOfxStatOK && status != kOfxStatReplyDefault) {
		throw std::runtime_error(what + " gave the status " + std::to_string(status));
	}
}

class Runner {
public:
	Runner(const Json& file, const std::string& bundle, bool original) : file_(file), original_(original)
	{
		HostOptions options = HostOptions::spec();
		options.metalRenderSupported = true;
		if (const Error error = bundle_.open(bundle); !error.ok()) {
			throw std::runtime_error(error.describe());
		}
		host_ = std::make_unique<MiniHost>(options);
		bundle_.setHost(host_->ofxHost());
		expect(host_->load(bundle_.plugin(0), bundle), "load");
		expect(host_->describe(), "describe");
	}
	~Runner() { host_->unload(); }

	trial::Stored run(const Json& one)
	{
		const bool transition = original_ && file_["original"].value("context", "") == "transition";
		Project project;
		project.width = trial::kWidth;
		project.height = trial::kHeight;
		project.frameRate = 24000.0 / 1001;
		project.firstFrame = 0;
		project.lastFrame = trial::kFrames - 1;
		const std::unique_ptr<Instance> instance = host_->createInstance(transition ? kOfxImageEffectContextTransition : kOfxImageEffectContextFilter, project);
		if (instance == nullptr) {
			throw std::runtime_error("the instance is not created");
		}
		RenderRequest request;
		request.time = one.value("time", 0);
		request.renderScale = {one.value("scale", 1.0), one.value("scale", 1.0)};
		request.depth = one.value("bits", 32) == 8 ? BitDepth::UInt8 : BitDepth::Float;
		request.gpu = one.value("gpu", false) ? GpuApi::Metal : GpuApi::None;
		const std::array<int, 4> window = trial::windowOf(one);
		// The host states a smaller window as the whole image, so a part is taken from a render in tiles.
		request.tileSize = one.contains("tile") ? 16 : 0;

		const trial::Painter painter = trial::painterOf(file_);
		const std::string source = transition ? kOfxImageEffectTransitionSourceFromClipName : "Source";
		instance->setInput(source, paint(painter, request));
		for (int frame = 0; frame < trial::kFrames; ++frame) {
			RenderRequest at = request;
			at.time = frame;
			instance->setInputAt(source, frame, paint(painter, at));
		}
		if (file_.contains("next")) {
			instance->setInput(transition ? kOfxImageEffectTransitionSourceToClipName : "p" + std::to_string(file_["next"].get<int>()), paint(trial::next, request));
		}
		instance->setCurrentTime(request.time);
		const auto change = [&](const char* step) {
			const Json values = one.value(step, Json::object());
			for (const auto& [key, value] : values.items()) {
				std::vector<double> numbers = trial::numbersOf(value);
				if (!original_ && typeOf(key) == "percent") {
					numbers[0] *= 100;
				}
				instance->setParam(nameOf(key), numbers);
				expect(instance->instanceChanged(nameOf(key), request.time), "the change of " + key);
			}
		};
		change("set");
		const Json clicks = one.value("click", Json::array());
		for (const auto& key : clicks) {
			expect(instance->instanceChanged(nameOf(key), request.time), "the click on " + key.get<std::string>());
		}
		std::this_thread::sleep_for(std::chrono::duration<double>(one.value("wait", 0.0)));
		change("then");
		if (one.contains("drag")) {
			const auto points = one["drag"].get<std::array<std::array<double, 2>, 2>>();
			static_cast<void>(instance->overlayDraw(request.time));
			if (instance->overlayPenDown({points[0][0], points[0][1]}, request.time) != kOfxStatOK) {
				throw std::runtime_error("no handle answers at the start of the drag");
			}
			static_cast<void>(instance->overlayPenMotion({points[1][0], points[1][1]}, request.time));
			static_cast<void>(instance->overlayPenUp({points[1][0], points[1][1]}, request.time));
		}

		const RenderResult result = instance->render(request);
		if (!result.ok()) {
			throw std::runtime_error("the render failed: " + instance->persistentMessage());
		}
		if (one.contains("tile") && result.tileCount < 2) {
			throw std::runtime_error("the effect took no tiles");
		}
		trial::Stored stored;
		stored.bounds = window;
		stored.device = result.gpu == GpuApi::Metal ? "Metal" : "CPU";
		const ImageView view = result.image.view();
		for (int y = window[1]; y < window[3]; ++y) {
			for (int x = window[0]; x < window[2]; ++x) {
				trial::Color c{};
				for (std::size_t i = 0; i < 4; ++i) {
					c[i] = readComponent(view.pixel(x, y), view.desc.depth, i);
				}
				stored.put(c);
			}
		}
		if (file_.contains("control") && !original_) {
			const auto* text = instance->param("p" + std::to_string(file_["control"].get<int>()));
			stored.control = text != nullptr && text->type() == kOfxParamTypeString ? "the host's own field" : "none";
		}
		for (const auto& [key, param] : file_["params"].items()) {
			if (typeOf(key) == "button") {
				continue;
			}
			std::vector<double> numbers = instance->param(nameOf(key))->numericValueAt(request.time);
			if (!original_ && typeOf(key) == "percent") {
				numbers[0] /= 100;
			}
			stored.params[key] = numbers;
		}
		return stored;
	}

private:
	std::string typeOf(const std::string& key) const { return file_["params"].at(key).value("type", "number"); }
	std::string nameOf(const std::string& key) const
	{
		const Json& param = file_["params"].at(key);
		return original_ ? param.value("original", key) : "p" + std::to_string(param["id"].get<int>());
	}
	const Json& file_;
	bool original_;
	Bundle bundle_;
	std::unique_ptr<MiniHost> host_;
};

}  // namespace

int main(int argc, char** argv)
{
	if (argc < 4) {
		return 2;
	}
	try {
		const Json file = trial::load(argv[1]);
		Runner runner(file, argv[2], argc > 4);
		return trial::runAll(file, argv[3], [&](const Json& one) { return runner.run(one); }) == 0 ? 0 : 1;
	} catch (const std::exception& e) {
		std::cerr << argv[1] << ": " << e.what() << "\n";
		return 1;
	}
}
