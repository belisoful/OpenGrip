// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Renders the cases of one effect in AEGrip's After Effects mini host.
// Usage: trial_ae <case file> <bundle> <output folder> [original]
#include "Case.hpp"

#include <minihost/AfterEffects.hpp>
#include <minihost/Memory.hpp>
#include <minihost/Panels.hpp>
#include <minihost/Pipl.hpp>

#include <chrono>
#include <thread>

using namespace minihost;
using trial::Json;

namespace {

using EntryFunction = std::int32_t (*)(std::int32_t, void*, void*, void**, void*, void*);

/*! The host's rows count down. */
Picture picture(const trial::Painter& painter)
{
	return {trial::kWidth, trial::kHeight, [painter](double x, double y, double seconds) {
		const trial::Color c = painter(x, trial::kHeight - y, int(std::lround(seconds * 24000 / 1001)));
		return PixelF{c[0], c[1], c[2], c[3]};
	}};
}

class Runner {
public:
	Runner(const Json& file, const std::string& path) : file_(file), bundle_(path), plugin_(entryOf(bundle_))
	{
		if (plugin_.setUp() != PF_Err_NONE) {
			throw std::runtime_error("the setup failed: " + plugin_.message);
		}
	}

	trial::Stored run(const Json& one)
	{
		AppliedEffect effect(plugin_, picture(trial::painterOf(file_)));
		const int frame = one.value("time", 0);
		effect.time = frame * 1001;
		if (file_.contains("next")) {
			effect.state.layers[indexOf(file_["next"])] = picture(trial::next);
		}
		const auto change = [&](const char* step) {
			const Json values = one.value(step, Json::object());
			for (const auto& [key, value] : values.items()) {
				const std::vector<double> v = trial::numbersOf(value);
				const std::string type = typeOf(key);
				const int index = indexOf(key);
				const PF_Err error = effect.change(index, [&](PF_ParamDef& def) {
					if (type == "point") {
						def.u.td.x_value = fixed(v[0]);
						def.u.td.y_value = fixed(trial::kHeight - v[1]);
					} else if (type == "angle") {
						def.u.ad.value = fixed(-v[0]);
					} else if (type == "toggle") {
						def.u.bd.value = v[0] != 0;
					} else if (type == "color") {
						const auto byte = [](double c) { return A_u_char(std::lround(c * 255)); };
						def.u.cd.value = {255, byte(v[0]), byte(v[1]), byte(v[2])};
					} else {
						def.u.fs_d.value = type == "percent" ? v[0] * 100 : v[0];
					}
				});
				expect(error, "the change of " + key, effect);
				if (type == "color") {
					effect.state.colors[index] = {1, float(v[0]), float(v[1]), float(v[2])};
				}
			}
		};
		change("set");
		const Json clicks = one.value("click", Json::array());
		for (const auto& key : clicks) {
			expect(effect.change(indexOf(key.get<std::string>())), "the click on " + key.get<std::string>(), effect);
		}
		std::this_thread::sleep_for(std::chrono::duration<double>(one.value("wait", 0.0)));
		change("then");
		if (one.contains("drag")) {
			const auto points = one["drag"].get<std::array<std::array<double, 2>, 2>>();
			Panel panel(effect);
			static_cast<void>(panel.draw());
			if (!panel.click(panel.fromLayer({points[0][0], trial::kHeight - points[0][1]})).handled()) {
				throw std::runtime_error("no handle answers at the start of the drag");
			}
			panel.drag(panel.fromLayer({points[1][0], trial::kHeight - points[1][1]}), true);
		}

		RenderSettings settings;
		settings.time = frame * 1001;
		settings.bits = one.value("bits", 32);
		settings.gpu = one.value("gpu", false);
		if (settings.gpu && !gpu_) {
			gpu_ = plugin_.setUpGpu();
			if (!gpu_) {
				throw std::runtime_error("the effect refuses the GPU");
			}
		}
		settings.downsampleX = settings.downsampleY = int(std::lround(1 / one.value("scale", 1.0)));
		const int height = trial::kHeight / settings.downsampleY;
		const std::array<int, 4> window = trial::windowOf(one);
		settings.requested = PixelRect{window[0], height - window[3], window[2], height - window[1]};
		const Rendered result = effect.render(settings);
		if (result.preRenderError != PF_Err_NONE || result.error != PF_Err_NONE) {
			throw std::runtime_error("the render failed: " + result.message);
		}
		trial::Stored stored;
		stored.bounds = window;
		stored.device = result.gpu ? "Metal" : "CPU";
		for (int y = window[1]; y < window[3]; ++y) {
			for (int x = window[0]; x < window[2]; ++x) {
				const int row = height - 1 - y;
				const bool inside = x >= result.result.left && x < result.result.right && row >= result.result.top && row < result.result.bottom;
				const PixelF p = inside ? result.at(x, row).premultiplied() : PixelF{};
				stored.put({p.r, p.g, p.b, p.a});
			}
		}
		if (file_.contains("control")) {
			View view;
			view.window = PF_Window_EFFECT;
			Panel panel(effect, view);
			stored.control = panel.draw(indexOf(file_["control"])).empty() ? "none" : "a row that draws";
		}
		for (const auto& [key, param] : file_["params"].items()) {
			if (typeOf(key) != "button") {
				stored.params[key] = valueOf(effect, key, frame * 1001 / 24000.0);
			}
		}
		if (const auto rules = takeBrokenRules(); !rules.empty()) {
			throw std::runtime_error("a rule of the host is broken: " + rules.front());
		}
		return stored;
	}

private:
	static EntryPoint entryOf(const Bundle& bundle) { return reinterpret_cast<EntryFunction>(bundle.symbol(Pipl::read(bundle.resource).entryPoint())); }
	static PF_Fixed fixed(double v) { return PF_Fixed(std::lround(v * 65536)); }
	static void expect(PF_Err error, const std::string& what, const AppliedEffect& effect)
	{
		if (error != PF_Err_NONE) {
			throw std::runtime_error(what + " failed: " + effect.message);
		}
	}
	std::vector<double> valueOf(AppliedEffect& effect, const std::string& key, double seconds)
	{
		const std::string type = typeOf(key);
		PF_ParamDef def{};
		if (effect.state.valueAt(indexOf(key), seconds, def) != PF_Err_NONE) {
			throw std::runtime_error("no value of " + key);
		}
		std::vector<double> out;
		if (type == "point") {
			out = {def.u.td.x_value / 65536.0, trial::kHeight - def.u.td.y_value / 65536.0};
		} else if (type == "angle") {
			out = {-def.u.ad.value / 65536.0};
		} else if (type == "toggle") {
			out = {double(def.u.bd.value)};
		} else if (type == "color") {
			// The definition holds 8 bits. The host keeps the exact color beside it.
			const auto exact = effect.state.colors.find(indexOf(key));
			out = exact != effect.state.colors.end() ? std::vector<double>{exact->second.red, exact->second.green, exact->second.blue}
				: std::vector<double>{def.u.cd.value.red / 255.0, def.u.cd.value.green / 255.0, def.u.cd.value.blue / 255.0};
		} else {
			out = {type == "percent" ? def.u.fs_d.value / 100 : def.u.fs_d.value};
		}
		effect.state.release(def);
		return out;
	}
	std::string typeOf(const std::string& key) const { return file_["params"].at(key).value("type", "number"); }
	int indexOf(const std::string& key) const { return indexOf(file_["params"].at(key)["id"]); }
	int indexOf(const Json& id) const
	{
		for (std::size_t i = 1; i < plugin_.params.size(); ++i) {
			if (plugin_.params[i].uu.id == id.get<int>()) {
				return int(i);
			}
		}
		throw std::runtime_error("no parameter " + id.dump());
	}
	const Json& file_;
	Bundle bundle_;
	Plugin plugin_;
	bool gpu_{false};
};

}  // namespace

int main(int argc, char** argv)
{
	if (argc < 4) {
		return 2;
	}
	try {
		const Json file = trial::load(argv[1]);
		Runner runner(file, argv[2]);
		return trial::runAll(file, argv[3], [&](const Json& one) { return runner.run(one); }) == 0 ? 0 : 1;
	} catch (const std::exception& e) {
		std::cerr << argv[1] << ": " << e.what() << "\n";
		return 1;
	}
}
