// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  analysis.hpp
	@brief A pass over the frames of the clip, and the records it leaves.
*/
#pragma once

#include <opengrip/changes.hpp>
#include <opengrip/image.hpp>

namespace opengrip {
inline namespace v0 {

struct AnalysisRange {
	/*! Without one: the clip's first and last frame. The same time in both measures one frame. */
	std::optional<Time> first{};
	std::optional<Time> last{};
	bool backward{false};
};

struct AnalysisFrame {
	Image image;
	Time time;
	std::int64_t index{0};  /*!< The frame's number in the clip, from 0. */
};

class AnalysisPass {
public:
	virtual ~AnalysisPass() = default;
	/*! Runs on one thread, frame after frame. Bytes in `record` are kept for the frame. */
	virtual Error frame(const AnalysisFrame& frame, Bytes& record) = 0;
	/*! Runs after the last frame. It writes what the whole pass found. */
	virtual Error ended(Writer& writer) { return static_cast<void>(writer), Error::none(); }
};

class Analysis : public Part {
public:
	using Maker = std::function<std::unique_ptr<AnalysisPass>(const Values&)>;
	/*! `make` reads the parameters as they are at the start. A pass cannot read them later. */
	Analysis(std::string key, Maker make) : key_(std::move(key)), make_(std::move(make)) {}
	const std::string& key() const { return key_; }
	const Maker& maker() const { return make_; }

private:
	std::string key_;
	Maker make_;
};

/*! The saved records. Empty before an analysis has ended. */
class Records {
public:
	Records() = default;
	explicit Records(std::shared_ptr<const detail::RecordMap> records) : records_(std::move(records)) {}
	bool empty() const { return records_ == nullptr || records_->empty(); }
	std::optional<Bytes> at(std::int64_t index) const;
	/*! The nearest record at or before a frame. */
	std::optional<Bytes> latest(std::int64_t index) const;

private:
	std::shared_ptr<const detail::RecordMap> records_;
};

inline Error Change::startAnalysis(const Analysis& analysis, const AnalysisRange& range)
{
	return access().analyze(analysis, range);
}

inline Error Change::startAnalysis(const Analysis& analysis)
{
	return access().analyze(analysis, {});
}

namespace detail {

/*! The frames an analysis measures, in their order. Empty when the range has none. */
std::vector<std::int64_t> framesOf(const AnalysisRange& range, const Clip& clip);
/*! The saved form of the records, and nothing for damaged bytes. */
Bytes encodeRecords(const RecordMap& records, Rate rate);
std::shared_ptr<const RecordMap> decodeRecords(std::span<const std::uint8_t> data);

}  // namespace detail

}  // namespace v0
}  // namespace opengrip
