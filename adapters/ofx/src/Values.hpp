// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  Values.hpp
	@brief What the hooks read and write of an applied effect.
*/
#pragma once

#include "AppliedEffect.hpp"

namespace opengrip {
inline namespace v0 {
namespace ofx {

/*! Reads the values of one action. Another time reads the host. */
class SnapshotReader final : public detail::Reader {
public:
	SnapshotReader(const AppliedEffect& effect, const grip::RenderSnapshot& snapshot, const Stage& stage) : effect_(effect), snapshot_(snapshot), stage_(stage), saved_(effect.saved()) {}
	detail::Stored read(const detail::ParamSpec& spec, std::optional<Time> at) const override;
	std::vector<Time> keyTimes(const detail::ParamSpec& spec) const override;
	std::optional<Bytes> saved(const std::string& key) const override;
	std::shared_ptr<const detail::RecordMap> records(const std::string& key) const override;
	const Saved& all() const { return *saved_; }

private:
	const AppliedEffect& effect_;
	const grip::RenderSnapshot& snapshot_;
	const Stage& stage_;
	std::shared_ptr<const Saved> saved_;
};

/*! Reads and writes the values as they are, at the host's current time. */
class LiveAccess final : public detail::Access {
public:
	LiveAccess(AppliedEffect& effect, double hostTime) : effect_(effect), stage_(effect.stageAt(hostTime)), time_(hostTime) {}

	detail::Stored read(const detail::ParamSpec& spec, std::optional<Time> at) const override;
	std::vector<Time> keyTimes(const detail::ParamSpec& spec) const override;
	std::optional<Bytes> saved(const std::string& key) const override;
	std::shared_ptr<const detail::RecordMap> records(const std::string& key) const override;
	Error write(const detail::ParamSpec& spec, const detail::Stored& value) override;
	Error writeKeys(const detail::ParamSpec& spec, const std::vector<std::pair<Time, detail::Stored>>& keys) override;
	Error save(const std::string& key, const Bytes& data) override;
	void show(const detail::ParamSpec& spec, bool on) override { effect_.setLook(spec, on, std::nullopt); }
	void enable(const detail::ParamSpec& spec, bool on) override { effect_.setLook(spec, std::nullopt, on); }
	void rename(const detail::ParamSpec& spec, const std::string& name) override;
	void entries(const detail::ParamSpec& spec, const std::vector<std::string>& names) override;
	Error analyze(const Analysis& analysis, const AnalysisRange& range) override;
	void message(const std::string& text) override { messages_.push_back(text); }
	std::optional<RGB> pickColor(const std::string& title, RGB start) override;
	Error movePlayhead(Time time) override;

	const Stage& stage() const { return stage_; }
	/*! Another moment, for a control that stays. */
	void moveTo(double hostTime);
	detail::Context context() const;
	const std::vector<std::string>& messages() const { return messages_; }
	/*! Closes the undo step. The next write opens another. */
	void endEdit() { edit_.reset(); }
	/*! The parameters written since the last call, each once. Nothing when not even saved data was written. */
	std::optional<std::vector<ParameterId>> takeWritten() { return std::exchange(written_, std::nullopt); }

private:
	/*! Puts every write of the hook into one undo step, which opens with the first. */
	void beginEdit();
	AppliedEffect& effect_;
	Stage stage_;
	double time_;
	std::optional<grip::ParamSet::Edit> edit_;
	std::vector<std::string> messages_;
	std::optional<std::vector<ParameterId>> written_;
};

/*! The values as a control of the effect reaches them, for as long as it stays. */
class ControlSession {
public:
	explicit ControlSession(AppliedEffect& effect) : effect_(effect), time_(effect.host().time().currentTime()), access_(effect, time_), context_(access_.context()), values_(context_, access_) {}
	ControlSession(const ControlSession&) = delete;
	ControlSession& operator=(const ControlSession&) = delete;

	ControlValues& values() { return values_; }
	LiveAccess& access() { return access_; }
	const LiveAccess& access() const { return access_; }
	/*! Follows the time and the place of an event. */
	void moveTo(double hostTime);
	/*! Runs the hooks for what the event wrote, and says whether it wrote anything. The writes until the step closes are
	    one undo step. */
	bool endEvent(bool closesStep = true);

private:
	AppliedEffect& effect_;
	double time_;
	LiveAccess access_;
	detail::Context context_;
	ControlValues values_;
};

/*! One question of the host, with the answer of `prepare`. */
class Query {
public:
	/*! `window` is the part the host wants, in its plane. Without one it is the whole image. */
	Query(const AppliedEffect& effect, const grip::RenderSnapshot& snapshot, const std::optional<grip::RectD>& window, Point scale);
	Query(const Query&) = delete;
	Query& operator=(const Query&) = delete;

	const Stage& stage() const { return stage_; }
	detail::Plan& plan() { return plan_; }
	const Error& error() const { return error_; }
	const detail::Context& context() const { return context_; }

private:
	Stage stage_;
	SnapshotReader reader_;
	detail::Context context_;
	/*! Reads a project that the host let nobody bring up to date. */
	detail::Context older_;
	std::unique_ptr<detail::UpgradedReader> upgraded_;
	detail::Plan plan_;
	Error error_{Error::none()};
};

}  // namespace ofx
}  // namespace v0
}  // namespace opengrip
