// SPDX-License-Identifier: MIT
// Copyright © 2026 Belisoful
/*!
	@file  effect.hpp
	@brief The effect: what it states about itself, and its nine hooks.
*/
#pragma once

#include <opengrip/detail/access.hpp>

namespace opengrip {
inline namespace v0 {

enum class EffectKind {
	Filter,
	Generator,   /*!< Without `kInput`. */
	Transition,  /*!< With `kNext` and `progress()`. */
};
enum class Alpha { Premultiplied, Straight };
/*! Up to 127, 15, and 15, which is what Adobe stores. */
struct Version {
	unsigned major{1}, minor{0}, patch{0};
};

/*! The identifiers a project saves. An empty one follows from the product and the key (section 13 of `Docs/API.md`). */
struct HostIds {
	std::string fxplug;       /*!< A UUID. */
	std::string openfx;
	unsigned openfxMajor{1};  /*!< A new number is a new effect to an OpenFX host. */
	std::string adobe;        /*!< The match name, up to 31 bytes. */
};

/*! Something an effect uses: a kernel, an analysis, saved data, a feature. It is a member of the effect. */
class Part {
public:
	Part() = default;
	virtual ~Part() = default;
	Part(const Part&) = delete;
	Part& operator=(const Part&) = delete;

	/*! An applied effect has another identifier from now on. A duplicate took one of its own. */
	virtual void renamed(const EffectId& from, const EffectId& to) const { static_cast<void>(from), static_cast<void>(to); }
	/*! No applied effect has the identifier any more. */
	virtual void ended(const EffectId& effect) const { static_cast<void>(effect); }
};

struct EffectDescriptor {
	std::string key;        /*!< Letters, digits, and `_`. It never changes after a release. */
	std::string name;
	std::string shortName;  /*!< For Adobe, when `name` is longer than 31 bytes. */
	std::string category;
	std::string about;
	Version version;
	int schema{1};          /*!< Raised when older projects need `upgrade`. */
	HostIds ids;
	EffectKind kind{EffectKind::Filter};
	Alpha alpha{Alpha::Premultiplied};

	bool variesOverTime{false};    /*!< The picture changes from frame to frame with the same values. */
	bool readsOtherTimes{false};   /*!< `prepare` names another time. */
	bool changesSize{false};       /*!< `prepare` calls `output`. */
	bool pixelLocal{false};        /*!< An output pixel depends on the same input pixel alone. */
	bool readsHiddenColor{false};  /*!< The effect shows color under a transparent alpha. */
	bool drawsOverlay{false};

	EffectDescriptor& uses(Part& part) { parts.push_back(&part); return *this; }
	/*! The build fails for a host without it. */
	EffectDescriptor& needs(Capability capability) { needed.push_back(capability); return *this; }

	/*! What `uses` and `needs` were given. */
	std::vector<const Part*> parts;
	std::vector<Capability> needed;
};

class Upgrade;
class Change;
class Panel;
class Prepare;
class Frame;
class Overlay;
class ControlValues;

/*! `setup` and `declare` run once, before everything else, and may write members. Every other hook can run on several
    threads at once. */
class Effect {
public:
	Effect() = default;
	virtual ~Effect() = default;
	Effect(const Effect&) = delete;
	Effect& operator=(const Effect&) = delete;

	/*! States what the effect is. It must not depend on the machine. */
	virtual void setup(EffectDescriptor& effect) = 0;
	virtual void declare(Parameters& params) { static_cast<void>(params); }
	/*! Gives new values for a project from an older `schema`. The result follows from the old values alone. */
	virtual Error upgrade(int fromSchema, Upgrade& values) const { return static_cast<void>(fromSchema), static_cast<void>(values), Error::none(); }
	/*! The user changed a parameter or clicked a button. */
	virtual Error changed(Change& change) const { return static_cast<void>(change), Error::none(); }
	/*! Hides, disables, and renames parameters, after a change and after a project opens. */
	virtual void refresh(Panel& panel) const { static_cast<void>(panel); }
	/*! Names what the render reads and yields. The same question gets the same answer. */
	virtual Error prepare(Prepare& prepare) const { return static_cast<void>(prepare), Error::none(); }
	virtual Error render(const Frame& frame) const = 0;
	/*! Adds the parts over the image. */
	virtual void overlay(Overlay& overlay) const { static_cast<void>(overlay); }
	/*! Makes the view of a parameter that has one. */
	virtual std::unique_ptr<View> control(ParameterId id, ControlValues& values) const { return static_cast<void>(id), static_cast<void>(values), nullptr; }
};

namespace detail {

using EffectMaker = std::function<std::unique_ptr<Effect>()>;
/*! Every effect of this binary, in the order of its files. */
std::vector<EffectMaker>& effectMakers();
struct Registration {
	explicit Registration(EffectMaker make) { effectMakers().push_back(std::move(make)); }
};

}  // namespace detail

}  // namespace v0
}  // namespace opengrip

/*! Makes a class a plug-in, once for each file and at global scope. */
#define OPENGRIP_EFFECT(Class) \
	static const ::opengrip::detail::Registration opengripRegistration([] { return std::make_unique<Class>(); });
