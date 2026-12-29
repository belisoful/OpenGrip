// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
// What Final Cut Pro and Motion add to the trial's wrapper: a change outside a hook runs at once, and the host sends
// the frames of an analysis after the call that asked for it. An effect that has none of this does without the file.
#include <opengrip/opengrip.hpp>

#import "FxGripAEEffect.h"

#include <aegrip/ae/effect/ParamEdit.hpp>

namespace {

using namespace opengrip;

/*! An analysis that runs in one applied effect. */
struct Pass {
	std::string effectId;
	std::shared_ptr<const Analysis> analysis;
	std::unique_ptr<detail::Recorder> recorder;
	Records records;
	CMTime start{kCMTimeZero};
	CMTime frameDuration{kCMTimeInvalid};
};

struct Passes {
	std::mutex mutex;
	std::map<const void*, std::shared_ptr<Pass>> byEffect;
	static Passes& shared()
	{
		static Passes passes;
		return passes;
	}
	std::shared_ptr<Pass> find(const void* effect)
	{
		const std::lock_guard lock(mutex);
		const auto found = byEffect.find(effect);
		return found == byEffect.end() ? nullptr : found->second;
	}
	void set(const void* effect, std::shared_ptr<Pass> pass)
	{
		const std::lock_guard lock(mutex);
		if (pass == nullptr) {
			byEffect.erase(effect);
		} else {
			byEffect[effect] = std::move(pass);
		}
	}
};

bool runNow(const std::string& effectId, const PostedChange& change)
{
	FxGripAEEffect* effect = [FxGripAEEffect effectWithInstanceIdentifier:effectId];
	if (effect == nil) {
		return false;
	}
	FxGripOOBParameterAccess* access = [effect startContextFlush];
	const auto declaration = effect.declaration;
	const BOOL done = [effect runCommand:base::Command::UserChangedParam apis:effect.apiManager atTime:access.currentTime hook:[&](aegrip::fxplug::EditHost& host, base::Instance& instance) {
		base::ParamChange own(0, instance, declaration->params(), host);
		Writer writer(own, instance.id());
		return change(writer);
	}];
	access.active = NO;
	return done;
}

Error startAnalysis(const std::string& effectId, bool backward, std::shared_ptr<const Analysis> analysis)
{
	FxGripAEEffect* effect = [FxGripAEEffect effectWithInstanceIdentifier:effectId];
	if (effect == nil) {
		return Error(ErrorCode::NotFound, "The effect is not open");
	}
	auto pass = std::make_shared<Pass>();
	pass->effectId = effectId;
	pass->analysis = std::move(analysis);
	Passes::shared().set((__bridge const void*)effect, pass);
	NSError* error = nil;
	const BOOL started = backward ? [effect startBackwardAnalysisAtLocation:kFxAnalysisLocation_CPU error:&error] : [effect startForwardAnalysisAtLocation:kFxAnalysisLocation_CPU error:&error];
	return started ? Error::none() : Error(ErrorCode::Unsupported, error == nil ? "The host starts no analysis" : error.localizedDescription.UTF8String);
}

const bool kInstalled = [] {
	detail::HostWays::shared().runNow = &runNow;
	detail::HostWays::shared().startAnalysis = &startAnalysis;
	return true;
}();

}  // namespace

@interface FxGripAEEffect (OpenGripTrial) <FxAnalyzer>
@end

@implementation FxGripAEEffect (OpenGripTrial)

- (BOOL)setupAnalysisForTimeRange:(CMTimeRange)range frameDuration:(CMTime)frameDuration error:(NSError**)error
{
	if (const auto pass = Passes::shared().find((__bridge const void*)self)) {
		pass->recorder = std::make_unique<detail::Recorder>(*pass->analysis);
		pass->records.setSpillThreshold(Records::kNeverSpill);
		pass->start = range.start;
		pass->frameDuration = frameDuration;
	}
	return [super setupAnalysisForTimeRange:range frameDuration:frameDuration error:error];
}

- (BOOL)analyzeFrame:(FxImageTile*)frame atTime:(CMTime)time error:(NSError**)error
{
	const auto pass = Passes::shared().find((__bridge const void*)self);
	if (pass != nullptr && pass->recorder != nullptr) {
		FxGripTilePixels* pixels = [FxGripTilePixels pixelsOfTile:frame error:error];
		if (pixels == nil) {
			return NO;
		}
		base::ImageView view;
		view.desc.bounds = {0, 0, int(pixels.width), int(pixels.height)};
		view.desc.regionOfDefinition = view.desc.bounds;
		view.data = reinterpret_cast<std::uint8_t*>(pixels.pixels);
		view.rowBytes = std::ptrdiff_t(pixels.rowBytes);
		const long index = std::lround(CMTimeGetSeconds(CMTimeSubtract(time, pass->start)) / CMTimeGetSeconds(pass->frameDuration));
		Bytes record;
		bool store = false;
		if (pass->recorder->analyze(view, base::Time(index), index, record, store)) {
			return NO;
		}
		static_cast<void>(pass->records.set(index, record));
	}
	return [super analyzeFrame:frame atTime:time error:error];
}

- (BOOL)cleanupAnalysis:(NSError**)error
{
	const void* key = (__bridge const void*)self;
	if (const auto pass = Passes::shared().find(key)) {
		Passes::shared().set(key, nullptr);
		post(pass->effectId, [pass](Writer& writer) { return detail::storeRecords(writer.host(), *pass->analysis, pass->records); });
	}
	return [super cleanupAnalysis:error];
}

@end
