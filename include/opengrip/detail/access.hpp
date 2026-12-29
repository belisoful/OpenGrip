// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  access.hpp
	@brief The side of the hooks that a host's adapter supplies. An effect does not use it.
*/
#pragma once

#include <opengrip/host.hpp>
#include <opengrip/parameters.hpp>

#include <map>

namespace opengrip {
inline namespace v0 {

/*! Names an applied effect in this session. A duplicate shares it until the user's first change of the copy. */
using EffectId = std::string;

class Analysis;
struct AnalysisRange;

namespace detail {

/*! When and where a hook runs, in the conventions of section 3 of `Docs/API.md`. */
struct Moment {
	Time time;
	std::int64_t frameIndex{0};
	std::optional<Clip> clip;
	Size size;
	Point scale{1, 1};
	bool draft{false};
	Rect requested;
	double progress{0};
	EffectId effectId;
	const Host* host{nullptr};
};

using RecordMap = std::map<std::int64_t, Bytes>;

/*! Reads an applied effect. The ones that a render gets are safe on several threads. */
class Reader {
public:
	virtual ~Reader() = default;
	/*! Without a time: at the time of the hook. Nothing for a value the host cannot give. */
	virtual Stored read(const ParamSpec& spec, std::optional<Time> at) const = 0;
	virtual std::vector<Time> keyTimes(const ParamSpec& spec) const { return static_cast<void>(spec), std::vector<Time>(); }
	/*! The bytes of a `StateEntry`. */
	virtual std::optional<Bytes> saved(const std::string& key) const = 0;
	/*! Null when the analysis has not ended. */
	virtual std::shared_ptr<const RecordMap> records(const std::string& key) const = 0;
};

/*! Reads and changes an applied effect, on the main thread. */
class Access : public Reader {
public:
	virtual Error write(const ParamSpec& spec, const Stored& value) = 0;
	virtual Error writeKeys(const ParamSpec& spec, const std::vector<std::pair<Time, Stored>>& keys) = 0;
	virtual Error save(const std::string& key, const Bytes& data) = 0;
	virtual void show(const ParamSpec& spec, bool on) = 0;
	virtual void enable(const ParamSpec& spec, bool on) = 0;
	virtual void rename(const ParamSpec& spec, const std::string& name) = 0;
	/*! The names of the rows, no more than the menu declares. */
	virtual void entries(const ParamSpec& spec, const std::vector<std::string>& names) = 0;
	virtual Error analyze(const Analysis& analysis, const AnalysisRange& range) = 0;
	virtual void message(const std::string& text) = 0;
	virtual std::optional<RGB> pickColor(const std::string& title, RGB start) = 0;
	virtual Error movePlayhead(Time time) = 0;
};

/*! What a hook object reads with. */
struct Context {
	const ParamTable* params{nullptr};
	const Reader* reader{nullptr};
	Moment moment;

	const ParamSpec& spec(ParameterId id) const;
};

/*! Runs a hook. An exception becomes an error, because none may reach a host. */
Error guarded(const std::function<Error()>& hook);

}  // namespace detail

/*! What can stand where a value is read: a parameter's handle, or a `StateEntry`. */
template <typename Handle>
concept Readable = !std::is_void_v<typename Handle::Value>;

namespace detail {

template <typename Handle>
concept StateHandle = requires(const Handle& handle) { { handle.key() } -> std::convertible_to<std::string>; };

template <Readable Handle>
typename Handle::Value readValue(const Context& context, const Handle& handle, std::optional<Time> at = std::nullopt)
{
	if constexpr (StateHandle<Handle>) {
		const std::optional<Bytes> data = context.reader->saved(handle.key());
		if (!data) {
			return typename Handle::Value{};
		}
		std::optional<typename Handle::Value> value = decodeSaved<typename Handle::Value>(*data);
		if (!value) {
			logOnce("The saved entry \"" + handle.key() + "\" holds data that this version cannot read. An empty one stands in.");
		}
		return value ? *std::move(value) : typename Handle::Value{};
	} else {
		const ParamSpec& spec = context.spec(handle.id);
		const Stored stored = context.reader->read(spec, at);
		if (std::holds_alternative<std::monostate>(stored)) {
			logOnce("The host gives no value for the parameter \"" + spec.key + "\". Its default stands in.");
		}
		return loadAs<Handle>(stored, spec);
	}
}

template <Readable Handle>
Error writeValue(const Context& context, Access& access, const Handle& handle, const typename Handle::Value& value)
{
	if constexpr (StateHandle<Handle>) {
		return access.save(handle.key(), encodeSaved<typename Handle::Value>(value));
	} else {
		const ParamSpec& spec = context.spec(handle.id);
		const std::optional<Stored> stored = storeAs<Handle>(value, spec);
		return stored ? access.write(spec, *stored) : Error::make(ErrorCode::InvalidValue, "The menu has no such entry.", spec.key);
	}
}

}  // namespace detail

}  // namespace v0
}  // namespace opengrip
