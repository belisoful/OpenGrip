// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
#include "Device.hpp"

#include <ofxgrip/ofx/effect/RenderComposite.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace opengrip {
inline namespace v0 {
namespace ofx {

using detail::Cells;
using detail::Grid;
using detail::ImageData;

namespace {

static_assert(sizeof(Pixel) == 4 * sizeof(float));

Pixel converted(const Pixel& pixel, const grip::ColorConversion& conversion)
{
	const grip::ColorVector color = conversion.apply({pixel.r, pixel.g, pixel.b});
	return {static_cast<float>(color[0]), static_cast<float>(color[1]), static_cast<float>(color[2]), pixel.a};
}

/*! A pixel in another alpha and another color. A color converts straight. */
Pixel formed(const Pixel& pixel, bool fromStraight, bool toStraight, const std::optional<grip::ColorConversion>& conversion)
{
	if (!conversion) {
		return fromStraight == toStraight ? pixel : (toStraight ? detail::divided(pixel) : detail::multiplied(pixel));
	}
	const Pixel color = converted(fromStraight ? pixel : detail::divided(pixel), *conversion);
	return toStraight ? color : detail::multiplied(color);
}

bool isStraight(const grip::ImageDesc& desc)
{
	return desc.premultiplication == grip::Premultiplication::Unpremultiplied;
}

grip::RectI pixelsOf(const Cells& cells)
{
	return {cells.left, cells.bottom, cells.right, cells.top};
}

/*! Whether the pixels are rows of `Pixel`. */
bool isPixels(const grip::ImageView& view)
{
	constexpr auto kPixel = static_cast<std::ptrdiff_t>(sizeof(Pixel));
	return view.desc.depth == grip::BitDepth::Float && view.desc.components == grip::Components::RGBA && view.rowBytes % kPixel == 0 && reinterpret_cast<std::uintptr_t>(view.data) % alignof(Pixel) == 0;
}

std::shared_ptr<grip::ImageBuffer> bufferOf(const Picture& picture, bool straight, int left = 0, int bottom = 0)
{
	grip::ImageDesc desc;
	desc.bounds = {left, bottom, left + picture.columns(), bottom + picture.rows()};
	desc.regionOfDefinition = desc.bounds;
	desc.premultiplication = straight ? grip::Premultiplication::Unpremultiplied : grip::Premultiplication::Premultiplied;
	auto buffer = std::make_shared<grip::ImageBuffer>(desc);
	const grip::ImageView view = buffer->view();
	for (int row = 0; row < picture.rows(); ++row) {
		for (int column = 0; column < picture.columns(); ++column) {
			const Pixel& in = picture.pixels()[static_cast<std::ptrdiff_t>(row) * picture.columns() + column];
			const Pixel out = straight ? detail::divided(in) : in;
			grip::writePixel(view, left + column, bottom + row, {out.r, out.g, out.b, out.a});
		}
	}
	return buffer;
}

grip::Value kernelValue(const KernelValue& value, bool pixelUnits, const Stage& stage)
{
	return std::visit([&](const auto& v) -> grip::Value {
		using V = std::decay_t<decltype(v)>;
		if constexpr (std::same_as<V, Point>) {
			// The library scales a point of the host's plane to the render's pixels.
			return grip::Value(pixelUnits ? stage.out(v) : grip::Point2D(v));
		} else if constexpr (std::same_as<V, Point3>) {
			return grip::Value(grip::Point3D(v));
		} else if constexpr (std::same_as<V, RGB>) {
			return grip::Value(grip::RGB(v));
		} else if constexpr (std::same_as<V, RGBA>) {
			return grip::Value(grip::RGBA(v));
		} else if constexpr (std::same_as<V, std::vector<double>>) {
			switch (v.size()) {
			case 1: return grip::Value(v[0]);
			case 2: return grip::Value(grip::Point2D{v[0], v[1]});
			case 3: return grip::Value(grip::Point3D{v[0], v[1], v[2]});
			case 4: return grip::Value(grip::RGBA{v[0], v[1], v[2], v[3]});
			default: return {};
			}
		} else {
			return grip::Value(v);
		}
	}, value.value);
}

}  // namespace

PixelForm PixelForm::of(const AppliedEffect& effect, const grip::RenderSnapshot& snapshot)
{
	PixelForm form;
	form.straight = effect.model().descriptor().alpha == Alpha::Straight;
	if (effect.model().linearLight() != nullptr) {
		if (const std::optional<grip::ColorSpace> host = snapshot.colorSpace(); host && host->transfer != grip::ColorTransfer::Linear) {
			const grip::ColorSpace linear{host->primaries, grip::ColorTransfer::Linear};
			form.in = grip::colorConversion(*host, linear);
			form.out = grip::colorConversion(linear, *host);
		}
	}
	return form;
}

Grid gridOf(const grip::ImageDesc& desc, const Stage& stage, const grip::Point2D& renderScale)
{
	const double aspect = desc.pixelAspect > 0 ? desc.pixelAspect : 1;
	return {{-stage.origin.x, -stage.origin.y}, {renderScale.x / aspect, renderScale.y}};
}

Image imageOf(const grip::ImageView& view, const Stage& stage, const PixelForm& form, const std::optional<Rect>& area, std::shared_ptr<const void> owner)
{
	if (!view.valid()) {
		return {};
	}
	const Grid grid = gridOf(view.desc, stage, view.desc.renderScale);
	const grip::RectI& all = view.desc.bounds;
	Cells cells{all.x1, all.y1, all.x2, all.y2};
	if (area) {
		const Cells wanted = detail::covering(grid, *area);
		cells = {std::max(cells.left, wanted.left), std::max(cells.bottom, wanted.bottom), std::min(cells.right, wanted.right), std::min(cells.top, wanted.top)};
	}
	if (cells.empty()) {
		return {};
	}
	const bool straight = isStraight(view.desc);
	if (isPixels(view) && straight == form.straight && !form.in) {
		const auto* first = reinterpret_cast<const Pixel*>(view.pixel(cells.left, cells.bottom));
		return Image(std::make_shared<const ImageData>(ImageData{grid, cells, first, view.rowBytes / static_cast<std::ptrdiff_t>(sizeof(Pixel)), std::move(owner)}));
	}
	auto pixels = std::make_shared<std::vector<Pixel>>();
	pixels->reserve(static_cast<std::size_t>(cells.columns()) * static_cast<std::size_t>(cells.rows()));
	for (int row = cells.bottom; row < cells.top; ++row) {
		for (int column = cells.left; column < cells.right; ++column) {
			const grip::PixelF in = grip::readPixel(view, column, row);
			pixels->push_back(formed({in.r, in.g, in.b, in.a}, straight, form.straight, form.in));
		}
	}
	const Pixel* first = pixels->data();
	return Image(std::make_shared<const ImageData>(ImageData{grid, cells, first, cells.columns(), std::move(pixels)}));
}

FrameDevice::FrameDevice(const AppliedEffect& effect, grip::RenderFrame& frame, const Stage& stage, const detail::Plan& plan)
: MemoryDevice(effect.model().descriptor().alpha), effect_(effect), frame_(frame), stage_(stage), plan_(plan), form_(PixelForm::of(effect, frame.snapshot)),
  grid_(gridOf(frame.outputIsGpu() ? frame.outputGpu.desc : frame.output.desc, stage, frame.args.renderScale))
{
}

const grip::InputImage* FrameDevice::find(Input input) const
{
	const auto planned = plan_.inputs.find(input);
	if (planned == plan_.inputs.end()) {
		return nullptr;
	}
	const std::optional<std::string> clip = effect_.connectedClip(planned->second.from);
	if (!clip) {
		return nullptr;
	}
	const double time = stage_.hostTime(planned->second.time);
	// The render's own time can lie between two frames, where the way through a rational time loses a little.
	const grip::InputImage* image = frame_.inputAt(*clip, std::abs(time - frame_.args.time) < 1e-3 ? frame_.args.time : time);
	return image != nullptr && image->connected ? image : nullptr;
}

Image FrameDevice::image(Input input) const
{
	const std::lock_guard lock(mutex_);
	if (const auto found = images_.find(input); found != images_.end()) {
		return found->second;
	}
	Image& image = images_[input];
	const grip::InputImage* source = find(input);
	if (source != nullptr && source->isGpu()) {
		detail::logOnce("The effect reads pixels of a frame on the GPU, which this host cannot give. The image is empty.");
	} else if (source != nullptr) {
		image = imageOf(source->view, stage_, form_, plan_.inputs.at(input).area, nullptr);
	}
	return image;
}

Rect FrameDevice::whole(Input input) const
{
	const auto planned = plan_.inputs.find(input);
	if (planned == plan_.inputs.end()) {
		return {};
	}
	const std::optional<grip::RectD> region = effect_.regionOf(planned->second.from, stage_.hostTime(planned->second.time));
	return region ? stage_.in(*region) : Rect{};
}

Error FrameDevice::forEachRow(const Row& work) const
{
	if (frame_.outputIsGpu()) {
		return Error::make(ErrorCode::Unsupported, "The effect cannot render on this device.", "It computes pixels in memory, and it names a kernel, so the host rendered on the GPU.");
	}
	const bool direct = isPixels(frame_.output) && !form_.out;
	std::mutex mutex;
	Error problem = Error::none();
	const grip::Error stopped = frame_.forEachBand([&](const grip::RectI& band) {
		const Error error = detail::guarded([&] {
			std::vector<Pixel> line(direct ? 0 : static_cast<std::size_t>(band.width()));
			for (int row = band.y1; row < band.y2; ++row) {
				const std::span<Pixel> pixels = direct ? std::span(reinterpret_cast<Pixel*>(frame_.output.pixel(band.x1, row)), static_cast<std::size_t>(band.width())) : std::span(line);
				work(row, band.x1, pixels);
				if (direct) {
					continue;
				}
				for (int column = band.x1; column < band.x2; ++column) {
					const Pixel out = formed(pixels[static_cast<std::size_t>(column - band.x1)], form_.straight, form_.straight, form_.out);
					grip::writePixel(frame_.output, column, row, {out.r, out.g, out.b, out.a});
				}
			}
			return Error::none();
		});
		if (error) {
			const std::lock_guard lock(mutex);
			problem = error;
		}
	});
	return problem ? problem : Error(stopped);
}

// ---- on any device ------------------------------------------------------------------------------------

Error FrameDevice::stageInput(Input input, bool straight, grip::KernelImage& image) const
{
	image = grip::stageImage(find(input));
	if (!image.connected || isStraight(image.desc()) == straight) {
		return Error::none();
	}
	if (!straight) {
		return grip::premultiplyStageImage(frame_, image);
	}
	grip::PixelStage divide;
	divide.operation = grip::PixelOperation::Unpremultiply;
	divide.image = image;
	divide.window = image.bounds();
	if (Error error = grip::makeStageImage(image, divide.destination)) {
		return error;
	}
	divide.destination.cpu.desc.premultiplication = grip::Premultiplication::Unpremultiplied;
	divide.destination.gpu.desc.premultiplication = grip::Premultiplication::Unpremultiplied;
	image = divide.destination;
	return grip::runRenderStage(frame_, std::move(divide));
}

Error FrameDevice::divideOutput() const
{
	grip::PixelStage divide;
	divide.operation = grip::PixelOperation::Unpremultiply;
	return grip::runRenderStage(frame_, std::move(divide));
}

Error FrameDevice::stageProblem() const
{
	// The stages blend in the host's color, and memory blends in the effect's.
	return form_.in ? Error::make(ErrorCode::Unsupported, "The effect cannot render on this device.", "A GPU frame in linear light offers kernels and copy.") : Error::none();
}

Error FrameDevice::finish() const
{
	const grip::ImageDesc& output = frame_.outputIsGpu() ? frame_.outputGpu.desc : frame_.output.desc;
	// The other way round, the component `Unpremultiply` multiplies the output.
	return !form_.straight && isStraight(output) ? divideOutput() : Error::none();
}

Error FrameDevice::copy(Input input) const
{
	if (!frame_.outputIsGpu()) {
		return MemoryDevice::copy(input);
	}
	grip::PixelStage stage;
	if (Error error = stageInput(input, form_.straight, stage.image)) {
		return error;
	}
	return stage.image.connected ? Error(grip::runRenderStage(frame_, std::move(stage))) : Error(grip::clearOutput(frame_));
}

Error FrameDevice::over(Input input, const Picture& picture, Point center) const
{
	if (!frame_.outputIsGpu()) {
		return MemoryDevice::over(input, picture, center);
	}
	if (picture.empty()) {
		return copy(input);
	}
	if (Error problem = stageProblem()) {
		return problem;
	}
	grip::PixelStage under;
	if (Error error = stageInput(input, false, under.image)) {
		return error;
	}
	if (Error error = under.image.connected ? grip::runRenderStage(frame_, std::move(under)) : grip::clearOutput(frame_)) {
		return error;
	}
	const int left = static_cast<int>(std::lround(grid_.column(center.x) - picture.columns() / 2.0));
	const int bottom = static_cast<int>(std::lround(grid_.row(center.y) - picture.rows() / 2.0));
	const std::shared_ptr<grip::ImageBuffer> pixels = bufferOf(picture, false, left, bottom);
	if (Error error = grip::compositeOver(frame_, pixels->view())) {
		return error;
	}
	return form_.straight ? divideOutput() : Error::none();
}

Error FrameDevice::place(Input input, const std::array<Point, 4>& to, double opacity) const
{
	if (!frame_.outputIsGpu()) {
		return MemoryDevice::place(input, to, opacity);
	}
	if (Error problem = stageProblem()) {
		return problem;
	}
	const std::optional<detail::Projection> forward = detail::Projection::toCorners(whole(input), to);
	const std::optional<detail::Projection> back = forward ? forward->inverse() : std::nullopt;
	grip::ResampleStage stage;
	if (Error error = stageInput(input, false, stage.image)) {
		return error;
	}
	if (!back || !stage.image.connected || !(opacity > 0)) {
		return grip::clearOutput(frame_);
	}
	// From an output pixel to a position, through the projection, and to a pixel of the input.
	const Grid from = gridOf(stage.image.desc(), stage_, frame_.args.renderScale);
	const detail::Projection position{{1 / grid_.scale.x, 0, grid_.start.x, 0, 1 / grid_.scale.y, grid_.start.y, 0, 0, 1}};
	const detail::Projection pixel{{from.scale.x, 0, -from.start.x * from.scale.x, 0, from.scale.y, -from.start.y * from.scale.y, 0, 0, 1}};
	stage.sourceFromDestination.m = pixel.after(back->after(position)).m;
	stage.filter = grip::ResampleFilter::Bilinear;
	if (Error error = grip::runRenderStage(frame_, std::move(stage))) {
		return error;
	}
	if (opacity < 1) {
		// A blend from nothing to the output.
		grip::PixelStage fade;
		fade.operation = grip::PixelOperation::Blend;
		fade.mix = static_cast<float>(opacity);
		if (Error error = grip::runRenderStage(frame_, std::move(fade))) {
			return error;
		}
	}
	return form_.straight ? divideOutput() : Error::none();
}

Error FrameDevice::dissolve(Input from, Input to, double amount) const
{
	if (!frame_.outputIsGpu()) {
		return MemoryDevice::dissolve(from, to, amount);
	}
	if (Error problem = stageProblem()) {
		return problem;
	}
	grip::PixelStage stage;
	stage.operation = grip::PixelOperation::Blend;
	stage.mix = static_cast<float>(std::clamp(amount, 0.0, 1.0));
	if (Error error = stageInput(from, false, stage.original)) {
		return error;
	}
	if (Error error = stageInput(to, false, stage.image)) {
		return error;
	}
	if (!stage.image.connected) {
		// A stage without an image takes the output, so the two change places.
		std::swap(stage.image, stage.original);
		stage.mix = 1 - stage.mix;
	}
	if (Error error = stage.image.connected ? grip::runRenderStage(frame_, std::move(stage)) : grip::clearOutput(frame_)) {
		return error;
	}
	return form_.straight ? divideOutput() : Error::none();
}

Error FrameDevice::run(const Kernel& kernel, const KernelRun& run) const
{
	const grip::KernelPrograms* programs = effect_.plugin().programs(kernel);
	if (programs == nullptr || programs->primary() == nullptr) {
		return Error::make(ErrorCode::Unsupported, "The effect cannot render.", "setup does not name the kernel \"" + std::string(kernel.embedded().name) + "\" with uses, or it has no build.");
	}
	if (Error error = programs->error()) {
		return error;
	}
	const grip::KernelProgram& program = *programs->primary();
	const grip::KernelMetadata& metadata = program.metadata;
	grip::KernelValueMap values;
	for (const KernelValue& value : run.values) {
		if (const grip::KernelBinding* binding = metadata.bindingForKey(value.key)) {
			values[binding->id] = kernelValue(value, binding->pixelUnits, stage_);
		} else {
			detail::logOnce("The kernel \"" + program.record.name + "\" has no key \"" + std::string(value.key) + "\".");
		}
	}
	// An input is converted before the run, because the callback has no error to give.
	std::vector<grip::KernelImage> sources(run.sources.size());
	for (std::size_t i = 0; i < sources.size(); ++i) {
		if (Error error = stageInput(run.sources[i], form_.straight, sources[i])) {
			return error;
		}
	}
	std::map<std::string_view, grip::KernelImage> named;
	for (const auto& [key, input] : run.images) {
		if (Error error = stageInput(input, form_.straight, named[key])) {
			return error;
		}
	}
	for (const auto& [key, picture] : run.pictures) {
		grip::KernelImage& image = named[key];
		if (picture.empty()) {
			continue;
		}
		const std::shared_ptr<grip::ImageBuffer> pixels = grip::kernelPicture(*bufferOf(picture, form_.straight));
		image.connected = true;
		image.cpu = pixels->view();
		image.owner = pixels;
		// Its numbers reach the kernel as they are.
		image.colorManaged = false;
	}
	const auto stated = [&](grip::ParameterId id) -> const KernelValue* {
		const auto found = std::find_if(run.values.begin(), run.values.end(), [&](const KernelValue& value) {
			const grip::KernelBinding* binding = metadata.bindingForKey(value.key);
			return binding != nullptr && binding->id == id;
		});
		return found == run.values.end() ? nullptr : &*found;
	};
	// The metadata can place an image: its center goes to a point, and a picture keeps its pixels, as `over` draws it.
	const auto placed = [&](const grip::KernelPlacement& placement, const grip::KernelImage& image, bool isPicture) {
		const grip::ImageDesc& desc = image.desc();
		const grip::RectI& all = desc.regionOfDefinition.empty() ? desc.bounds : desc.regionOfDefinition;
		const KernelValue* position = stated(placement.position);
		const Point* center = position != nullptr ? std::get_if<Point>(&position->value) : nullptr;
		double scale = 1;
		if (placement.scale != grip::kParameterIdNone) {
			const KernelValue* value = stated(placement.scale);
			const double* number = value != nullptr ? std::get_if<double>(&value->value) : nullptr;
			scale = number != nullptr ? *number : 0;
		}
		if (center == nullptr || !(scale > 0)) {
			// Every pixel reads one point outside the image.
			return grip::Transform2D{{0, 0, static_cast<double>(all.x1 - all.width()), 0, 0, static_cast<double>(all.y1 - all.height()), 0, 0, 1}};
		}
		const Grid own = isPicture ? grid_ : gridOf(desc, stage_, frame_.args.renderScale);
		const double x = own.scale.x / grid_.scale.x / scale;
		const double y = own.scale.y / grid_.scale.y / scale;
		return grip::Transform2D{{x, 0, (all.x1 + all.x2) / 2.0 - x * grid_.column(center->x), 0, y, (all.y1 + all.y2) / 2.0 - y * grid_.row(center->y), 0, 0, 1}};
	};
	const auto prepare = [&](grip::KernelDispatch& dispatch) {
		dispatch.imageBounds = pixelsOf(detail::covering(grid_, plan_.output));
		dispatch.sources = sources;
		dispatch.frames.assign(metadata.frames.size(), {});
		for (const auto& [key, image] : named) {
			if (const int place = metadata.frameIndexForKey(key); place >= 0) {
				dispatch.frames[static_cast<std::size_t>(place)] = image;
			} else if (const grip::KernelBinding* binding = metadata.bindingForKey(key)) {
				dispatch.keyedImages[binding->id] = image;
				if (const grip::KernelPlacement* placement = metadata.placementOf(binding->id); placement != nullptr && image.connected) {
					const bool isPicture = std::any_of(run.pictures.begin(), run.pictures.end(), [&](const auto& one) { return one.first == key; });
					dispatch.placements[binding->id] = placed(*placement, image, isPicture);
				}
			}
		}
	};
	return grip::runKernel(frame_, {.program = program, .values = values, .cacheKey = "opengrip." + program.record.name, .log = effect_.host().log(), .prepare = prepare});
}

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
