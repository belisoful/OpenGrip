// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// Renders the cases of one effect in the host that FxGrip's adapter tests use. This program holds every effect.
// Usage: trial_fxplug <case file> <output folder>
#include "Case.hpp"

#import "Support/AETestHost.h"

using trial::Json;

/*! The test host has no analysis. This one runs it as Final Cut Pro does: after the call that asked for it. */
@interface TrialHost : AETestHost <FxAnalysisAPI_v2>
@property BOOL isAsked;
@property BOOL isBackward;
- (void)runAnalysisOf:(FxGripTileableEffect*)effect;
@end

@implementation TrialHost

- (FxAnalysisState)analysisStateForEffect { return self.isAsked ? kFxAnalysisState_AnalysisRequested : kFxAnalysisState_NotAnalyzing; }

- (BOOL)startForwardAnalysis:(FxAnalysisLocation)location error:(NSError**)error
{
	self.isAsked = YES;
	self.isBackward = NO;
	return YES;
}

- (BOOL)startBackwardAnalysis:(FxAnalysisLocation)location error:(NSError**)error
{
	self.isAsked = YES;
	self.isBackward = YES;
	return YES;
}

- (BOOL)startForwardAnalysis:(FxAnalysisLocation)location ofParameter:(UInt32)parameterID error:(NSError**)error { return NO; }
- (BOOL)startBackwardAnalysis:(FxAnalysisLocation)location ofParameter:(UInt32)parameterID error:(NSError**)error { return NO; }

- (void)runAnalysisOf:(FxGripTileableEffect*)effect
{
	self.isAsked = NO;
	id<FxAnalyzer> analyzer = (id<FxAnalyzer>)effect;
	const CMTimeRange clip = CMTimeRangeMake(self.start, self.duration);
	CMTimeRange range = clip;
	NSError* error = nil;
	BOOL works = [analyzer desiredAnalysisTimeRange:&range forInputWithTimeRange:clip error:&error] && [analyzer setupAnalysisForTimeRange:range frameDuration:self.frameDuration error:&error];
	const FxRect bounds = FxGripRectMake(0, 0, int(self.imageSize.width), int(self.imageSize.height));
	for (int i = 0; works && i < trial::kFrames; ++i) {
		@autoreleasepool {
			const int frame = self.isBackward ? trial::kFrames - 1 - i : i;
			FxImageTile* tile = [FxImageTile stubTileWithPixelBounds:bounds pixelFormat:kCVPixelFormatType_128RGBAFloat device:MTLCreateSystemDefaultDevice()];
			tile.imagePixelBounds = bounds;
			FxGripTilePixels* pixels = [FxGripTilePixels pixelsForTile:tile error:&error];
			[pixels forEachRow:^(simd_float4* row, NSInteger left, NSInteger y, NSUInteger width) {
				for (NSUInteger x = 0; x < width; ++x) {
					self.framePainter(frame, row + x, left + NSInteger(x), y);
				}
			}];
			works = pixels != nil && [pixels writeToTile:tile error:&error] && [analyzer analyzeFrame:tile atTime:[self timeOfFrame:frame] error:&error];
		}
	}
	if (!works || ![analyzer cleanupAnalysis:&error]) {
		throw std::runtime_error(std::string("the analysis failed: ") + (error.localizedDescription.UTF8String ?: ""));
	}
}

@end

namespace {

simd_float4 premultiplied(const trial::Color& c) { return simd_make_float4(c[0] * c[3], c[1] * c[3], c[2] * c[3], c[3]); }

class Runner {
public:
	explicit Runner(const Json& file) : file_(file) {}

	trial::Stored run(const Json& one)
	{
		const trial::Painter painter = trial::painterOf(file_);
		const double scale = one.value("scale", 1.0);
		const int frame = one.value("time", 0);
		TrialHost* host = [[TrialHost alloc] init];
		host.imageSize = host.wellSize = host.viewerImageSize = CGSizeMake(trial::kWidth, trial::kHeight);
		host.frameDuration = CMTimeMake(1001, 24000);
		host.duration = CMTimeMultiply(host.frameDuration, trial::kFrames);
		host.now = [host timeOfFrame:frame];
		host.framePainter = ^(NSInteger at, simd_float4* pixel, NSInteger x, NSInteger y) { *pixel = premultiplied(painter((x + 0.5) / host.scale, (y + 0.5) / host.scale, int(at))); };
		host.painter = ^(simd_float4* pixel, NSInteger x, NSInteger y) { host.framePainter(frame, pixel, x, y); };
		if (file_.contains("next")) {
			host.wells[@(file_["next"].get<int>())] = ^(simd_float4* pixel, NSInteger x, NSInteger y) { *pixel = premultiplied(trial::next((x + 0.5) / host.scale, (y + 0.5) / host.scale, 0)); };
		}
		NSString* title = @(file_["title"].get<std::string>().c_str());
		if ([AETestHost classOfEffect:title] == nil) {
			throw std::runtime_error("the effect is not registered");
		}
		FxGripTileableEffect* effect = [host addEffect:title];
		if (host.lastError != nil) {
			throw std::runtime_error(host.lastError.localizedDescription.UTF8String);
		}
		change(host, one.value("set", Json::object()));
		const Json clicks = one.value("click", Json::array());
		for (const auto& key : clicks) {
			[effect parameterClicked:idOf(key)];
			if (host.isAsked) {
				[host runAnalysisOf:effect];
			}
		}
		if (one.contains("wait")) {
			CFRunLoopRunInMode(kCFRunLoopDefaultMode, one["wait"], false);
		}
		change(host, one.value("then", Json::object()));
		if (one.contains("drag")) {
			drag(host, title, one["drag"].get<std::array<std::array<double, 2>, 2>>());
		}

		host.scale = scale;
		host.quality = kFxQuality_HIGH;
		host.bitsPerChannel = one.value("bits", 32);
		const std::array<int, 4> window = trial::windowOf(one);
		const FxRect part = FxGripRectMake(window[0], window[1], window[2], window[3]);
		FxGripTilePixels* pixels = [host renderEffect:effect frame:frame tile:one.contains("tile") ? &part : NULL];
		if (pixels == nil) {
			throw std::runtime_error(std::string("the render failed: ") + (host.lastError.localizedDescription.UTF8String ?: ""));
		}
		trial::Stored stored;
		stored.bounds = window;
		stored.device = "not stated";  // The host cannot tell where the adapter ran the work.
		for (int y = window[1]; y < window[3]; ++y) {
			for (int x = window[0]; x < window[2]; ++x) {
				const simd_float4 p = [pixels pixelAtX:x y:y];
				stored.put({p.x, p.y, p.z, p.w});
			}
		}
		if (file_.contains("control")) {
			NSView* view = [(id<FxCustomParameterViewHost_v2>)effect createViewForParameterID:file_["control"].get<UInt32>()];
			stored.control = view == nil ? "none" : "a view in the inspector";
		}
		for (const auto& [key, param] : file_["params"].items()) {
			const std::string type = typeOf(key);
			if (type == "button") {
				continue;
			}
			std::vector<double> numbers;
			for (NSNumber* number in [host[idOf(key)] valueAtTime:[host timeOfFrame:frame]]) {
				numbers.push_back(number.doubleValue);
			}
			if (type == "point") {
				numbers = {numbers.at(0) * trial::kWidth, numbers.at(1) * trial::kHeight};
			}
			stored.params[key] = numbers;
		}
		return stored;
	}

private:
	void change(TrialHost* host, const Json& values)
	{
		for (const auto& [key, value] : values.items()) {
			std::vector<double> v = trial::numbersOf(value);
			if (typeOf(key) == "point") {
				v = {v[0] / trial::kWidth, v[1] / trial::kHeight};
			}
			NSMutableArray* numbers = [NSMutableArray array];
			for (const double number : v) {
				[numbers addObject:@(number)];
			}
			AETestParameter* parameter = host[idOf(key)];
			if (parameter == nil) {
				throw std::runtime_error("no parameter " + key);
			}
			parameter.value = numbers;
			NSError* error = nil;
			if (![host.effect parameterChanged:UInt32(idOf(key)) atTime:host.now error:&error]) {
				throw std::runtime_error("the change of " + key + " failed");
			}
		}
	}

	/*! The viewer shows a pixel of the image as a pixel, from its lower left corner. */
	static void drag(TrialHost* host, NSString* title, const std::array<std::array<double, 2>, 2>& points)
	{
		NSString* className = [[AETestHost registrationOfEffect:title][kProPlugPlugIn_ClassNameProperty] stringByAppendingString:@"_Overlay"];
		FxGripOnScreenControl* overlay = [[NSClassFromString(className) alloc] initWithAPIManager:host];
		NSInteger part = 0;
		[overlay hitTestOSCAtMousePositionX:points[0][0] mousePositionY:points[0][1] activePart:&part atTime:host.now];
		if (part == 0) {
			throw std::runtime_error("no handle answers at the start of the drag");
		}
		BOOL updates = NO;
		[overlay mouseDownAtPositionX:points[0][0] positionY:points[0][1] activePart:part modifiers:0 forceUpdate:&updates atTime:host.now];
		[overlay mouseDraggedAtPositionX:points[1][0] positionY:points[1][1] activePart:part modifiers:0 forceUpdate:&updates atTime:host.now];
		[overlay mouseUpAtPositionX:points[1][0] positionY:points[1][1] activePart:part modifiers:0 forceUpdate:&updates atTime:host.now];
	}

	std::string typeOf(const std::string& key) const { return file_["params"].at(key).value("type", "number"); }
	NSUInteger idOf(const std::string& key) const { return file_["params"].at(key)["id"].get<NSUInteger>(); }
	const Json& file_;
};

}  // namespace

int main(int argc, char** argv)
{
	if (argc < 3) {
		return 2;
	}
	@autoreleasepool {
		try {
			const Json file = trial::load(argv[1]);
			Runner runner(file);
			return trial::runAll(file, argv[2], [&](const Json& one) {
				@autoreleasepool {
					return runner.run(one);
				}
			}) == 0 ? 0 : 1;
		} catch (const std::exception& e) {
			std::cerr << argv[1] << ": " << e.what() << "\n";
			return 1;
		}
	}
}
