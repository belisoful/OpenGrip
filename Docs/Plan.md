# OpenGrip Plan

Date: 2026-12-29. Status: the developer accepted section 10 on 2026-12-29. The trial of section 11 is done, and [Trial.md](Trial.md) has its results. The developer approved the first half of step 3, the API document, on the same day. The developer accepted [API.md](API.md) on 2026-12-29, and the OpenFX adapter passes the five examples in the mini host and in Resolve on the Mac. Windows with OfxGrip's editors, and with views of the effect, pass in the mini host. They have not run in Resolve yet.

OpenGrip is the common plug-in API of the Grip family. An author writes one effect, and it runs in Final
Cut Pro and Motion (through FxGrip), in Resolve, Nuke, Natron, and other OpenFX hosts (through OfxGrip),
and in After Effects and Premiere Pro (through AEGrip).

The plan was checked against these commits: FxGrip `496b2c9`, OfxGrip `fede742`, AEGrip `fdc90a5`,
FxGrip-Examples `03cc7aa`, OfxGrip-Examples `1f6638d`, AEGrip-Examples `5a51802`.

## 1. Summary

- **The three libraries already show what a common API must look like.** The same 54 effects exist on each
  of them. Section 2 compares their sources.
- **OpenGrip's effect has the shape of AEGrip's**: one constant object per effect, the data of an applied
  effect passed in, and one step before the render that names everything the render reads. That shape is
  the strictest of the three, so the other hosts can serve it. The reverse does not hold.
- **Three host adapters** connect it to the native layers of FxGrip, OfxGrip, and AEGrip.
- **The shim has two parts.** The adapters fill in what a host lacks, by fixed rules that are reported to the
  author. A second, thin part builds an existing OfxGrip or AEGrip effect for the other hosts through the
  adapters the libraries already have. An Objective-C effect of FxGrip stays on FxPlug.
- **OpenGrip-Examples** gets all 54 effects in two forms, 108 sources in all.
- **Six decisions** shape the work. The developer has made them (section 10).

## 2. What the ports prove

Each example exists on its own library and as a port on the other libraries' adapters. The table compares the
port's source with the original's. It leaves out comments, includes, the namespace, and the entry macro.

| Original written for | Runs on | Result |
| --- | --- | --- |
| AEGrip | OpenFX, through OfxGrip's AEGrip adapter | All 54 have a port. In 53 at most 4 lines differ: labels, categories, identifiers, and kernel names. RandomFrameAccess, Title, and Trail also change a line or two of code |
| AEGrip | FxPlug, through FxGrip's AEGrip adapter | 18 of 18 ported files are identical. The other 36 are not tried |
| OfxGrip | FxPlug, through FxGrip's OfxGrip adapter | 20 of 21 files are identical, and one line of Snow differs. The 21 files hold 23 effects |
| OfxGrip's native layer | Adobe, through AEGrip's OfxGrip adapter | 5 lines change in the simplest effect. More change where an effect names contexts, GPU paths, or planes |
| FxGrip (Objective-C, Swift) | OpenFX and Adobe | No source moves. Each port is written again in C++ in FxGrip's model |

What this settles:

1. **An effect written in AEGrip's shape moves between hosts almost unchanged.** An effect in OfxGrip's shape
   moves with more care.
2. **Naming the inputs before the render is necessary.** FxPlug and Adobe both require it. An OfxGrip effect may
   ask for a frame inside its render, so FxGrip's adapter first runs a trial render on small images to learn
   what is read.
3. **An object per instance is costly on Adobe.** AEGrip's OfxGrip adapter keeps a table of objects that the host
   can end at any time.
4. **An analysis must take the frames as they come.** FxPlug delivers them after the click. AEGrip's analysis reads
   them inside the click, so FxGrip's AEGrip adapter has to refuse it.

Limits of this evidence: no Adobe application has run any of it. The FxPlug ports ran in Motion 7.0 and not in
Final Cut Pro. Resolve ran the OpenFX ports.

## 3. The decisions of October 2026, checked

| Decision | What became of it | Recommendation |
| --- | --- | --- |
| The contract is a C interface, and the C++ SDK is the main author API (15) | OfxGrip built a C interface of 261 lines and a Rust crate over it. It covers a manifest, parameters, and a CPU render. It has no kernels, frames at other times, overlays, or features | Keep it, with two changes. The C++ API is proven first on all hosts, and the C interface follows from it. The C interface covers the effect contract and leaves the tools out. See 4.2 |
| The host adapters live in the OpenGrip repository (section 2 of that plan) | Both layering documents name OpenGrip as a user of their native layer | Keep |
| OpenGrip 1.0 targets the 2.x host libraries (14) | None of the libraries has a 1.0 | Keep for 1.0. OpenGrip 0.x builds on today's libraries at pinned commits |
| Dependencies point one way | Holds. No host library names OpenGrip in its code | Keep |
| OpenGrip accepts the restrictions that parity requires (9) | The ports found the restrictions. Section 6 lists them | Keep, and report each one to the author |
| Saved render state on every host (D-002) | Holds. AEGrip dropped the shadow copy of the parameters, because it holds no keyframes | Keep it without the shadow copy |
| Scripting bridge in OpenGrip (D-007, proposed) | Resolve's part is in OfxGrip, and Final Cut Pro's part is in FxGrip | Keep. Not in the first releases |
| Parameters declared as data in JSON5 (`Comparison.md`, 5.4) | OfxGrip and AEGrip both moved to declarations in code. The manifest became part of their FxGrip adapters | Change: declare in code. A tool writes the declaration as JSON for tests and documents |
| FxGrip is rebased onto a C++ core (`Comparison.md`, 5.2) | Superseded by the decision that each library is tuned to its own host | Drop |

## 4. Architecture

### 4.1 Layers

```
  effect source (C++, later C and Rust)
 ──────────────────────────────────────────────────────────────────────
  opengrip        SDK: effect, declaration, parameters, prepare, render,
                  state, overlay, controls, analysis, features, capabilities
  opengrip/c      the same effect contract in C
 ──────────────────────────────────────────────────────────────────────
  opengrip::fxplug        opengrip::ofx           opengrip::ae
  Objective-C++           C++                     C++
 ──────────────────────────────────────────────────────────────────────
  FxGrip                  OfxGrip `ofx/`          AEGrip `ae/`
 ──────────────────────────────────────────────────────────────────────
  GripTruck: the tools that move there after the comparison (section 8)
```

Rules:

- The SDK includes no host SDK. It includes no header of a host library either, with one exception: `opengrip/tools.hpp` gives a
  closed list of names to the host library's tool types (section 12 of [API.md](API.md)).
- An adapter uses only the public API of its library. A need for a private path is a gap in that library. It is
  reported to the session that owns the library and fixed there.
- The adapters never include each other. A binary contains one adapter.
- An adapter contains no effect logic.
- The rules for code inside a host's process apply: static linking, hidden symbols, a versioned inline
  namespace, and no Objective-C class without a prefix of the product.

### 4.2 The contract and the author API

An author derives from `opengrip::Effect`. The sketch shows the shape. [API.md](API.md) has the final names, and it counts where the
two differ.

```cpp
class Wipe final : public opengrip::Effect {
	void setup(EffectDescriptor& effect) override
	{
		effect.key = "wipe";
		effect.name = "Wipe";
		effect.kind = EffectKind::Transition;
	}
	void declare(Parameters& params) override
	{
		angle_ = params.angle(1, "angle", "Angle");
		softness_ = params.number(2, "softness", "Softness").range(0, 1).defaultValue(0.1);
	}
	Error prepare(Prepare& frame) const override      // names what the render reads and yields
	{
		frame.request(kInput);
		frame.request(kNext);
		return Error::none();
	}
	Error render(const Frame& frame) const override;  // reads the requested images and the snapshot
	AngleParam angle_;
	NumberParam softness_;
};
OPENGRIP_EFFECT(Wipe)
```

**The object.** One object exists per effect and process. `setup` and `declare` may write its members. Every other
hook is `const`, so the compiler rejects most code that is unsafe on several threads (D-003).

| Hook | FxGrip | OfxGrip | AEGrip |
| --- | --- | --- | --- |
| `setup`, `declare` | Plug-in properties, parameter creation | `describe`, `describeInContext` | `setup`, `declareParams`, and the PiPL step |
| `upgrade` | After opening | The snapshot, and `created` | With the next change |
| `changed` | `parameterChanged`, clicks | `changed` | `paramChanged` |
| `refresh` | After a change and after opening | After a change and after opening | `updateParamsUI` |
| `prepare` | Plug-in state, `scheduleInputs`, both rectangle calls | Region of definition, regions of interest, frames needed, identity, start of render | `preRender` |
| `render` | `renderDestinationImage` | `render` | `render` |
| `overlay`, `control` | On-screen control, custom parameter view | Interact, the plug-in's window | `createOverlay`, `createControl` |
| `analysis` | The host's analyzer | OfxGrip's pass | AEGrip's pass |

`prepare` can run several times for one frame. It is `const`, and the same arguments must give the same answer.

**The C interface.** Decision 15 stands: function tables with a `size` field, plain structs, opaque handles, and no
exception across the boundary. Two points change:

- **Order.** The C++ API passes three adapters before the C interface is frozen. A C interface designed first would
  have to state every feature before one is tested. To keep the C++ API expressible in C, the hooks take handle-like
  objects and plain data, and a small effect in C and one in Rust join the tests as soon as the hooks settle.
- **Path.** C++ authors do not go through the C tables. An effect and its adapter are linked into one binary, so
  the detour gains nothing there. Both faces stand on the same core.

### 4.3 Identity and parameters

- **Effect.** A stable `key` gives the default identifiers. An author can state each host's own: the FxPlug UUID, the
  OpenFX identifier, and Adobe's match name of at most 31 bytes. A product that moves from another library keeps
  the ones its projects contain.
- **Parameters.** Each has a key and a number. OpenFX saves the key. FxPlug and Adobe save the number.
  - Author numbers run from 1 to 4900. OpenGrip uses 4901 to 5000.
  - 5001 to 9900 are for the extra parameters Adobe needs, such as a group's end or a color's alpha: the parameter's number plus 5000.
  - 9901 to 9999 belong to the host libraries. FxGrip's licensing starts at 9980 today.
  - A retired number stays in the declaration.
- **Names** longer than 31 bytes need a short form for Adobe. The build reports one that is missing.

| Type | FxPlug | OpenFX | Adobe |
| --- | --- | --- | --- |
| Number, percent, integer | Native | Native | Slider |
| Angle, counterclockwise in degrees | Native | Native | Native, sign turned |
| Toggle, button, group | Native | Native | Native |
| Choice with stable entry keys | Native, saved as an index | Native, saved as an index | Native, saved as an index. Entries are only appended on every host |
| Color | Native | Native | Native, with a slider for the alpha |
| Point | Native | Native | Native |
| 3D point | A point and a depth slider | Native | After Effects. Premiere: a point and a slider |
| Text, font | Native | Native text. The font is a menu | A saved value with an editor in the row |
| Second image | Image well | Optional clip | Layer parameter |
| Path | Native, or drawn in the viewer | Drawn in the viewer | Mask, or drawn in the viewer |
| Curves, gradient, histogram | Row editor | Editor in a window | Row editor |
| Custom value of the author's type | Custom parameter | Custom parameter | Arbitrary data |

**Writes.** A hook that may write gets an object with the setters. No other code can write. FxPlug and OpenFX would
allow more, and Adobe does not. For a write from a window or a companion application, `postChange` runs the author's
function at once where the host allows it, and at the user's next change elsewhere. A waiting change is in memory only, and
it is lost when the project closes first.

### 4.4 State

| Tier | Holds | Saved | Follows undo |
| --- | --- | --- | --- |
| Parameters | What the user edits | Yes | Yes |
| Instance state: keyed, versioned bytes | Analysis records, bakes, generated clips, versions | Yes | On Adobe. In OpenFX and FxPlug it depends on the host |
| Instance objects | Windows, caches | No. The host can end one at any time | No |
| Snapshot | Values, time, scale, and what `prepare` added | No | — |

- The snapshot is built once per render and never changes. A render has no other way to read a parameter.
- Data that this version cannot read stays in the project until the author's code replaces it.
- `prepare` states every outside dependency of the picture, because Adobe caches by that key.

### 4.5 Time

Times are rational. The frame number is derived. An effect gets the time in the clip, the effect's range, and each
input's range. The timecode of the timeline is a capability. FxPlug gives it, OpenFX does not, and Premiere gives
the media's.

### 4.6 Images and color

One form for every host, which the existing adapters already produce:

- Positions are full-size square pixels with y up, and the origin is the image's lower left corner.
- Pixels appear as premultiplied 32-bit float RGBA, whatever the host's frame holds.
- An author can ask for straight color. Adobe's frames are straight, so nothing is lost there. A premultiplied
  form loses the color under a transparent alpha.
- Values are display-encoded by default, as OpenFX hosts and Adobe give them. FxPlug's adapter asks for that form. An
  effect can ask for linear light, and the adapter converts where the color space is known. A menu names it elsewhere.
- The render scale is part of the frame. A length in pixels is stated at full size.

### 4.7 Rendering and kernels

- An effect has a kernel, a CPU render, or both. The Slang contract of D-009 stays as it is, and one kernel
  source serves every host.
- The `GripKernel` module itself differs. FxGrip's copy has `gripStraight`, `gripPremultiplied`, `gripSampleCubic`, and
  `gripLevels`. The copies in OfxGrip and AEGrip lack them. The tile structure is 560 bytes in all three. GripTruck's plan
  starts the one official module from FxGrip's copy. GripTruck prepares that common text now. Until the libraries carry it, an OpenGrip kernel does not use these four functions.
- The adapter runs a kernel on the frame's own device and queue, with the host library's engine. GripTruck's engine can
  replace it later, if the comparison of section 8 moves the engine there. All three read the same kernel files.
- The GPU paths told to a host follow from the builds that exist for every kernel of the effect.
- `render` has no raw access to the device and its buffers yet (section 18 of [API.md](API.md)).
- FxPlug delivers Metal textures only. A CPU render gets a copy in memory and writes back.
- On macOS all hosts use Metal. Windows and Linux have CUDA and OpenCL in OpenFX hosts today. AEGrip has no GPU path
  on Windows yet.

### 4.8 On-screen controls

The overlay parts (points, rectangles, circles, dials, curves, paths) are drawn and hit-tested by code that names no
host. It runs in Motion and in Resolve today, and for After Effects in the mini host. OpenGrip takes it as it is. Premiere's
support is unknown
(AEGrip's question L-07).

### 4.9 Custom controls

A control is a view content: it draws into an image and gets pointer and key events. The author names it once. The
adapter picks the place:

| Host | Place |
| --- | --- |
| Final Cut Pro, Motion | The inspector row |
| After Effects | The row in the Effect Controls panel |
| Resolve and other OpenFX hosts | The plug-in's window, opened by a button. A small control can sit over the image |
| Premiere Pro | A window, until a live run shows more |

A native view, such as a web page or a video, always uses the window outside FxPlug.

### 4.10 Analysis

The author supplies a pass with a beginning, one call per frame, and an end. `changed` starts it and returns. OpenFX and
After Effects run it inside the click. FxPlug runs it when the host sends the frames. The records go into the instance
state when it ends. Premiere lends no frames, so the capability is off there.

### 4.11 Presets

A preset is a `.fxpreset` file with the numbers and values of parameters. It states OpenGrip as its writer and
holds the units of 4.3 and 4.6. Files of FxGrip, FxFactory, OfxGrip, and AEGrip hold other units and are
converted when they apply. AEGrip's FxGrip adapter does this today. In Premiere a preset with keyframes applies its values
only.

### 4.12 Licensing

All three libraries have the seam of D-010: named providers, a cached status, and a watermark that an author cannot
leave out. OpenGrip states the provider and the product in `setup`, and each adapter installs its library's own feature.
The licensed state is in the snapshot. A provider can differ by host, because StoreKit sells Final Cut Pro products
only and an OpenFX product sells through FxFactory or a license file.

### 4.13 Features of one host

An author has three steps, from the most common to the most specific:

1. **Ask for a capability.** `host.has(Capability::Keyframes)`. The question is never the host's name (D-005).
2. **Use a host extension.** `host.extension<opengrip::ofx::Resolve>()` gives an object or nothing. Each adapter has
   its own: Resolve's page and source path, Nuke's planes and views, After Effects' camera and lights, Premiere's clip
   facts, Final Cut Pro's 3D space and FCPXML.
3. **Write a part for one host.** A source file listed for one host only gets the library's own object:
   `FxGripTileableEffect`, `ofxgrip::ImageEffect`, or AEGrip's hook arguments.

Nothing is dropped in silence. The build writes a report per effect and host with every feature that is missing or takes
another form. An author can mark a feature as required, and the build then fails for a host without it.

## 5. The host adapters

The existing adapters show the size of the work, counted in lines without the copied files:

| Adapter that exists | Lines |
| --- | --- |
| FxGrip, for OfxGrip effects | about 8,500 |
| FxGrip, for AEGrip effects | about 5,000 |
| OfxGrip, for AEGrip effects | about 12,400 |
| AEGrip, for OfxGrip effects | about 10,700 |

OpenGrip's three should be of the same order each. They know the hard cases from these four.

| | `opengrip::fxplug` | `opengrip::ofx` | `opengrip::ae` |
| --- | --- | --- | --- |
| Process | Outside the host | Inside | Inside |
| Base | A generated class over `FxGripTileableEffect` or `FxGripTileableGenerator` | `ofxgrip::ImageEffect` | `aegrip::Effect` |
| Instance data | FxGrip's parameter data | `ofxgrip_state` | Sequence data and `InstanceState` |
| Snapshot travels in | The plug-in state | Built at the start of the render | Pre-render data |
| Inputs | Tile requests | Regions and frames needed | Layer requests |
| Pixels | Metal textures | Metal, CUDA, OpenCL, memory | Metal, memory |
| Overlay | FxGrip's on-screen control classes | Interact | Composition and layer panels |
| Bundles | One app with many effects | Many effects per bundle | One effect per bundle |

**FxGrip.** Missing in FxGrip today: a 3D point, the image's size before the first render, and a placement kept to whole
pixels (`FxGrip-Examples/Ports/Gaps.md`). Lights are missing in Final Cut Pro. The adapter is Objective-C++ and links the
built framework.

**OfxGrip.** The nearest match. OpenGrip uses a small part of what `ImageEffect` offers. Its regions, frames, and
identity actions all call `prepare`, as OfxGrip's AEGrip adapter does. Missing in OpenFX: views among the host's controls,
the timeline's timecode, the easing of a keyframe, and new entries in a menu that is shown (Resolve).

**AEGrip.** The shape is the same, so this adapter is mostly names, coordinates, and color. Missing on Adobe: several
effects in one bundle, frames that were not named, planes, and a color with an alpha in one control. Missing in
Premiere: keyframe writes, frames for an analysis, new menu entries, and possibly drawing in panels.

## 6. What cannot be made common

| Subject | Where it exists | What an effect gets elsewhere |
| --- | --- | --- |
| Transition | OpenFX | A filter with a second image and a slider |
| Retimer | OpenFX, in hosts with that context | A filter that reads another time. The clip's length stays |
| Generator | FxPlug, OpenFX | On Adobe, an effect that ignores its input |
| Motion and disparity planes | Nuke, and Natron's own planes | A second image that holds the vectors |
| "The output is the input" as an answer | OpenFX | A copy |
| Writing at any time | OpenFX, FxPlug | The user's next change |
| Writing keyframes | Everywhere except Premiere | The value at the current time |
| Changing a menu's entries | After Effects, FxPlug, Natron | The declared entries stay |
| Frames for an analysis | Everywhere except Premiere | The analysis is off |
| Moving the playhead | FxPlug, After Effects | Resolve refuses it |
| A place in the host's 3D scene | FxPlug, After Effects | The effect's own camera |
| Views among the controls | FxPlug, After Effects (drawn) | A window |
| Several effects in one binary | FxPlug, OpenFX | One bundle each on Adobe |
| Object tracking | macOS, over Apple's Vision | The capability is off |

Each row becomes a capability with a stated fallback. The table comes from the gap lists of the three
`*-Examples` repositories.

## 7. The shim

"Act as a shim for them" has three readings.

| Reading | What it takes | Recommendation |
| --- | --- | --- |
| **A. OpenGrip fills in what a host library or its host lacks** | The fallbacks of section 6, inside each adapter | Yes, always |
| **B. A plug-in written for one library runs on the other hosts through OpenGrip** | See below | Yes, as a thin layer |
| **C. OpenGrip loads a finished binary of one host in another host** | An OpenFX host inside an Adobe and an FxPlug plug-in, and an Adobe host inside the others | No. It depends on private host behavior, and Adobe's headers cannot be shared |

**How B works.** The host libraries already have the adapters. The shim picks the right one:

| Source written in | In OpenFX hosts | In Adobe hosts | In Final Cut Pro and Motion |
| --- | --- | --- | --- |
| OfxGrip's API | OfxGrip itself | AEGrip's OfxGrip adapter | FxGrip's OfxGrip adapter |
| AEGrip's API | OfxGrip's AEGrip adapter | AEGrip itself | FxGrip's AEGrip adapter |
| FxGrip's model in C++ | OfxGrip's FxGrip adapter | AEGrip's FxGrip adapter | FxGrip's OfxGrip adapter, which includes that model |
| FxGrip in Objective-C or Swift | No | No | FxGrip itself |

OpenGrip adds one header per source API, one registration macro, and one CMake function. The header picks the includes
and the namespace of the host that is built. The macro takes every host's identifiers. The author's file then needs no
copy per host. This is not built or tried yet. It rests on the comparison in section 2.

- The last cell of the third row is proven for five effects (Cutout, Follow, Grade, Remote, Title). The 13 ports of
  Apple's examples in that model have not run there.
- FxGrip's model in C++ is not spelled the same in OfxGrip and AEGrip. FxBrightness differs in its registration, its
  identifiers, and two capability flags. The shim's header has to cover that, or the two libraries agree on one form.
- OfxGrip effects that name contexts, planes, or OpenCL and CUDA flags need those lines guarded for Adobe.
- An Objective-C effect cannot leave FxPlug. It needs Apple's frameworks, a process of its own, and a Mac. Its author
  ports it to OpenGrip or to FxGrip's model in C++.
- The alternative is new adapters for the three source APIs on top of OpenGrip's own API. They would repeat work of the
  size in section 5 three times and gain nothing for the author.

The examples depend on this reading: "adapter layer examples" needs B.

## 8. Relation to what exists

| Existing part | OpenGrip |
| --- | --- |
| Native layers of the three libraries | Uses them |
| The six adapters in the host libraries | Leaves them alone and routes to them for shim B. They stay with their owners |
| Knowledge in those adapters | Reuses it. The code is the developer's own under MIT, so tested pieces can be taken over: tile conversion, the analysis session, generated classes, and coordinate and color conversion |
| Mini hosts and FxGrip's test hosts | Uses them |
| OfxGrip's C interface and Rust crate | Leaves them. They serve OpenFX alone |
| Reference code in `local/` | Ideas only. Git ignores the folder |

After OpenGrip 1.0 the developer can decide whether new portability work still goes into the six adapters.

### The border with GripTruck

The test: a type that has a meaning without a plug-in host, an effect, or a render request belongs to GripTruck.

| GripTruck | OpenGrip | Host libraries |
| --- | --- | --- |
| Error, time, timecode, geometry, color, values, paths, curves, gradients, and their file forms | Effect contract, declaration, parameter model and numbers | Host profiles and quirks |
| Image descriptions, views, and raw GPU handles | Snapshot, state tiers, `prepare` and `render` | Everything that includes a host SDK |
| Kernel contract, engine, backends, Slang build | Capabilities, fallbacks, and the report | Packaging: PiPL, Info.plist, bundles |
| Overlay parts, view contents, editors, text, windows | Which control goes where on which host | Mini hosts |
| Scene, particles, inference, tracking | The feature that attaches an engine to an effect | |
| Licensing seam, providers, watermark | The product's declaration | |
| Reading and writing `.fxpreset` | The meaning of a preset and the unit conversion | |
| Image comparison and golden files | The runner that compares hosts | |
| The reader of a kernel's metadata, which returns neutral records | Making parameters from those records | The same, for their own effects |
| Interfaces for threading, log, and paths | The scripting bridge (D-007) | Services for persistence, feedback, and timing |

OpenGrip depends on GripTruck and the host libraries. GripTruck depends on none of them. GripTruck's plan (section 3) has the
same table. GripTruck gets no C interface, so OpenGrip's C header defines its own forms of time, images, and GPU handles. The
types and images in OpenGrip's public API are agreed with GripTruck before either fixes them.

**The order of 2026-12-29.** GripTruck's plan (section 6) records a decision of the developer. FxGrip, OfxGrip, and AEGrip
first become as specific to their hosts as they can. Then the three are compared, tool by tool, and a tool moves to
GripTruck or stays. So the table says where a shared tool belongs. It does not say that every tool moves.

This has four effects here:

- **Tools.** OpenGrip writes no second copy of an engine, an editor, or a control. Each adapter uses the tools of its host
  library, for as long as they stay there.
- **Basic types.** The effect contract needs time, point, rectangle, color, and an image view before GripTruck has them.
  OpenGrip 0.x defines these few itself, as plain structures. They are provisional until GripTruck's types are agreed.
- **Adapters.** The host libraries' APIs will change. A native adapter starts when the owner of its library says that the
  API it needs is settled. The spike uses pinned commits and does not wait.
- **Drift.** OfxGrip and AEGrip share 75 tool headers today, and FxGrip's adapters carry copies. They may differ more
  later. The comparison between hosts shows when that changes a picture.

## 9. OpenGrip-Examples

### 9.1 Forms

| Form | Folder | Source |
| --- | --- | --- |
| Direct port | `Native/<name>` | One source on OpenGrip's API, for every host |
| Adapter layer | `Adapter/<name>` | The original in its own library's model, for every host through shim B |

The 54 effects are what remains when copies are merged. Similar effects with different originals stay apart, such as
TemporalBlur and FxTemporalBlur. The 108 sources share their kernels where the picture is the same.

Apple's originals are Objective-C and Swift. Their adapter form is the C++ version in FxGrip's model that OfxGrip-Examples
and AEGrip-Examples have. Apple's own files are never committed.

### 9.2 Marks

| Mark | Meaning |
| --- | --- |
| A | Needs frames for an analysis. Off in Premiere |
| K | Writes keyframes. Writes one value in Premiere |
| W | Has a control of its own. A row in FxPlug and After Effects, a window or the viewer in OpenFX, open in Premiere |
| 2 | Reads a second image. Resolve's Edit page offers no input for one, so it shows its source there |
| T | A transition in OpenFX, a filter elsewhere |
| M | Its full form runs on some hosts only. The note says what is lost |

Check: **P** compares pixels with the original. **S** checks the picture by itself, because scenes, text, or random
numbers differ between frameworks.

### 9.3 From FxGrip-Examples (Apple's, FxGrip's model)

| Example | Shows | Marks | Check |
| --- | --- | --- | --- |
| Fx3DBox | A scene with a camera | M: the host's own 3D space in FxPlug, the composition's camera in After Effects | S |
| FxBrightness | A kernel, linear light | — | P |
| FxBrightnessAnalysis | An analysis | A, 2. After Effects analyzes the effect's own input only | P |
| FxDynamicBrightness | A menu that writes keyframes | K. M: easing in FxPlug only | P |
| FxSimpleScale | A changed output size | — | P |
| FxGradientCheckerboard | A generator, a gradient editor | W | P |
| FxPictureInPicture | A placed second image | 2 | P |
| FxShape | Handles, drawing outside the source | — | P |
| FxSimpleColorCorrector | A color wheel, a translated panel, other instances | W. M: Resolve and Premiere do not move the playhead | P |
| FxTemporalBlur | Frames at other times | — | P |
| FxTimeCodeFilter | Text, time | M: the timeline's start timecode in FxPlug only | S |
| FxTimeCodeGenerator | Text in a generator | M: as above | S |
| FxTimeCodeImageWell | The size of another image | 2. M: as above | S |

FxDynamicBrightness and FxSimpleScale come from FxDynamicRegistration, which registers two effects from a list. OpenGrip
shows that with one example bundle on FxPlug and OpenFX. Adobe gets two bundles.

### 9.4 From OfxGrip-Examples

| Example | Model of the original | Shows | Marks | Check |
| --- | --- | --- | --- | --- |
| Exposure | OfxGrip | A CPU filter, mask and mix | 2 | P |
| Ramp | OfxGrip | A generator | — | P |
| Wipe | OfxGrip | A transition | T, 2 | P |
| Speed | OfxGrip | A retimer | M: a filter outside OpenFX's retimer context | P |
| Move | OfxGrip | A transform with handles | M: Nuke alone joins transforms | P |
| Vignette | OfxGrip | The smallest kernel effect | — | P |
| Soft Focus | OfxGrip | Inference on an image | — | P |
| Clouds | OfxGrip | Inference as a generator | — | P |
| Light Leak | OfxGrip | A generated clip that is saved | — | P, by the clip's values |
| Snow | OfxGrip | Particles in 3D | — | S |
| VectorScale | OfxGrip | Motion planes | M: planes in Nuke only, an image of vectors elsewhere | P |
| DissolveTransition | OfxGrip | A transition with a kernel | T, 2 | P |
| Gain | OfxGrip | Values made from parameters, a label in the viewer | — | P |
| RandomFrameAccess | OfxGrip | Frames the effect computes | M: they are named in `prepare` | P |
| TemporalBlur | OfxGrip | Weighted frames | — | P |
| Product | OfxGrip | Trial license, menus, an older version | — | P |
| Bounce | OfxGrip | A simulation saved in the project | — | S |
| Trail | OfxGrip | Shutter, channels | — | P |
| Grade | FxGrip | Levels, curves, presets with a browser | W, K for presets with keyframes | P |
| Cutout | FxGrip | A path | M: the host's masks in FxPlug and After Effects, a drawn path elsewhere | P |
| Follow | FxGrip | Object tracking | A, W. M: macOS only, because it needs Vision | P, after a fixed track |
| Remote | FxGrip | A companion application | M: Adobe applies a message at the next change | P |
| Title | FxGrip | Text, a fade by keyframes | K | S |

### 9.5 From AEGrip-Examples (the After Effects samples, AEGrip's model)

| Example | Shows | Marks | Check |
| --- | --- | --- | --- |
| Checkout | Another image at another time, a dialog | 2 | P |
| CircleUI | An ellipse handle | — | P |
| ColorBox | A control in the panel | W | P |
| ColorGrid | A grid of colors, a color picker | W. M: the host's picker in After Effects, the system's elsewhere | P |
| Convolutrix | A CPU filter on straight color | — | P |
| GammaTable | A saved table | — | P |
| HistoGrid | A measured frame in a control | W, A | P |
| InvertProcAmp | A kernel written twice | — | P |
| Noise | A picture that changes with time | — | P |
| Paramarama | Every parameter type | M: a 3D point is a point and a slider in FxPlug | P |
| PathMaster | A mask and a saved count | M: as Cutout | P |
| Portable | The host's name and facts | M: the text differs by host | P |
| Resizer | A border, a light's color | M: lights in After Effects and Motion | P |
| Shifter | A moved copy | — | P |
| Skeleton | The smallest effect | — | P |
| SmartyPants | The background under a transparent pixel | M: the background in After Effects only | P |
| Supervisor | Menus and controls that depend on others | M: Resolve and Premiere keep the declared entries | P |
| Transformer | A second image in a blend mode | 2 | P |

### 9.6 Which examples cannot run everywhere

- **Does not work on some platform:** Follow, which needs macOS.
- **Loses its main purpose on a host:** FxBrightnessAnalysis, HistoGrid, and Follow in Premiere, and VectorScale outside
  Nuke.
- **Runs with one part in another form:** every other example with a mark.
- **Open until AEGrip's live runs:** every control and overlay in Premiere.

### 9.7 Checking a port

1. Render the original in its own library's mini host, and keep the frames. Apple's 13 originals have no headless test, so
   the C++ version in FxGrip's model is their reference, and Motion or Final Cut Pro shows the original beside it.
2. Render the direct port and the adapter form in each host's mini host with the same values.
3. Compare each with the original, and the hosts with each other.
4. A difference above the limit is a bug, or a line in `Gaps.md` with its reason.

Limits taken from the existing tests: the rounding step at 8 and 16 bits, 0.0002 for float frames on a GPU, and 0.001 at
the edges of text. A gap that a port shows goes to the owner of the library that has it.

### 9.8 The private repository

`OfxGrip-Examples` is private. Its 23 own effects are already public as ports in FxGrip-Examples and AEGrip-Examples. Its
adapter forms of Apple's 13 effects are not public in that version. AEGrip-Examples has a public version of them, and
OpenGrip-Examples can start from that one. Decision 6 covers the publication.

## 10. Decisions for the developer

The developer accepted all six on 2026-12-29.

| # | Question | Answer |
| --- | --- | --- |
| 1 | What should the shim do? | A and B of section 7: fill in what a host lacks, and build existing OfxGrip and AEGrip effects for the other hosts through the adapters that exist. No C |
| 2 | One constant object per effect, with the applied effect's data passed in? | Yes. You chose this for AEGrip on 2026-12-26, and the ports confirm it for all hosts |
| 3 | When does the C interface come? | After the C++ API has passed on all three hosts. It covers the effect contract, not the tools |
| 4 | May the spike of section 11 be built? | Yes. It is small, it can be thrown away, and it tests the open parts of the API |
| 5 | Is MIT the license of OpenGrip and OpenGrip-Examples? | Yes. FxGrip, OfxGrip, and AEGrip use it |
| 6 | When does OpenGrip-Examples go to GitHub, and as what? | Work locally first. Create it as a public repository when the first set passes. Creating it, each push, and each publication wait for your yes |

## 11. Certain, open, and the order

### 11.1 Certain

The finished ports or the host APIs settle these parts, so a later decision does not change them:

| Part | Why |
| --- | --- |
| Parameters with a key and a number, and the number ranges | OpenFX saves names, and the other two save numbers. Adobe's extra parameters set the author's limit |
| The immutable snapshot | D-002, built in OfxGrip and AEGrip, and the plug-in state in FxGrip |
| Inputs named before the render | Two of the three host APIs require it |
| Coordinates, alpha, and angle of 4.3 and 4.6 | The adapters of FxGrip and AEGrip already convert to this form |
| The Slang kernel contract | D-009. The binding rules and the tile structure are the same on every host. The module's helper functions are not yet (4.7) |
| Overlay parts | The same code draws in Motion, in Resolve, and in AEGrip's mini host |
| The table of section 6 | Read from the finished ports |
| The list of examples and how a port is checked | Follows from the repositories |
| Case files and the comparison between hosts | They depend on frames and values, not on the API's names |

Building only the certain parts gives a test tool, the case files, and the declaration rules. An API needs the
answers to decisions 1 to 3.

### 11.2 Open

| Part | What settles it |
| --- | --- |
| The final names of the C++ API | The API document of step 3. The trial showed that the form works |
| `postChange`, an analysis that ends later, and where a control goes, in a real host | Steps 3 to 5. The trial showed them in the mini hosts |
| Whether Final Cut Pro and Motion load an app that CMake built | Step 4. The trial built and signed one, and did not register it |
| Anything in Premiere beyond software rendering | AEGrip's live phase from 2026-12-30: questions L-06, L-07, L-19, L-20 |
| Straight color, row order, and rounding on Adobe | L-08, L-13, L-17 |
| The final types in the API | OpenGrip's own few types first, then GripTruck's after the comparison of the libraries |
| Which tools are common, and which differ by host | The comparison of the finished host libraries |
| DirectX 12 and CUDA on Adobe | AEGrip after 0.1 |

### 11.3 Order

| Step | Work | Waits for | Done when |
| --- | --- | --- | --- |
| 0 | This plan | — | The developer has answered section 10 |
| 1 (done) | The comparison tool, the case format, and cases for five examples | Decision 4, or a yes to this step alone | The five originals give stored frames in their own mini hosts |
| 2 (done) | The spike: a small OpenGrip header over the AEGrip-shaped API, which all three libraries already offer (AEGrip itself, OfxGrip's adapter, FxGrip's adapter). Examples: Vignette, Wipe, CircleUI, FxBrightnessAnalysis, Title | Decisions 1, 2, 4 | One source of each runs in all three mini hosts, and the plan's open points have answers |
| 3 (done on the Mac; on Linux in the mini host) | The API document and the native OpenFX adapter | Step 2, and OfxGrip's settled API | The five examples pass in OfxGrip's mini host and in Resolve |
| 4 | The FxPlug adapter | Step 3, and FxGrip's settled API | They pass in the test host, Motion, and Final Cut Pro |
| 5 | The Adobe adapter | Step 3, and AEGrip's settled API after its live phase | They pass in the mini host, and live while the subscription lasts |
| 6 | Shim B and the adapter forms | Decision 1 | All 54 adapter forms build for every host |
| 7 | The direct ports, in groups: kernels and CPU filters, second images and transitions, time, controls, analysis, 3D and inference | Steps 3 to 5 | Each group passes section 9.7 |
| 8 | The C interface and a Rust example | Step 5 | The same small effect in C++, C, and Rust gives the same frames on every host |
| 9 | 1.0 | The comparison of the tools, the types agreed with GripTruck, and the 2.x host libraries | Every example passes on every host and platform that supports it |

Why the spike sits on the AEGrip-shaped API: it already runs on every host, so one thin adapter covers three hosts. It
inherits that route's limits, for example the refused analysis on FxPlug. The spike therefore shows the gap and does not
ship.

OpenFX comes first among the real adapters, because Resolve is installed, CI is public, and it covers three platforms.

## 12. Testing

| Layer | What runs | Where |
| --- | --- | --- |
| Core | Declaration, numbers, snapshot, state, presets | Every platform, no host |
| Null host | A small host inside OpenGrip that calls the hooks in order and checks the rules: the same answer from `prepare`, no read that was not requested, damaged saved data | Every platform |
| Mini hosts | OfxGrip's `OfxGrip::minihost`, AEGrip's `AEGrip::minihost` with its Premiere mode, FxGrip's `FxPlugStub` with a test host like the one in `FxGrip-Examples/Ports` | OpenFX: macOS, Windows, Linux. Adobe: macOS, Windows. FxPlug: macOS |
| Comparison | One case file per example with values, times, sizes, scale, depth, tiles, and gestures | See below |
| Live | Final Cut Pro, Motion, Resolve now. Adobe during AEGrip's subscription | The shared queue of the test machine |

**One effect on all hosts.** Each host has a small runner that reads the case file, makes the same input picture, drives
its mini host, and writes frames in the form of 4.6 with a record of the parameters. The comparison tool reads these
folders. So Xcode, CMake, and Adobe's SDK need not meet in one build. It reports:

- each host against the original
- the hosts against each other
- CPU against GPU
- tiles against the whole frame
- a saved and reopened effect against the first one

**CI.** OpenFX and the core run in public CI. FxPlug needs the private SDK repository that FxGrip uses. Adobe's SDK has
no private repository yet, so those tests run on the Mac and the Windows machine until AEGrip has one.

**Disk.** The example builds that exist take 1.6 to 3.1 GB each. OpenGrip builds one host at a time by default, groups the
FxPlug effects into a few plug-ins, and links examples without full debug information.

## 13. Risks

| Risk | Answer |
| --- | --- |
| The common API becomes the smallest common part | Capabilities, host extensions, and per-host files (4.13) |
| Adobe's live hosts contradict the mini host | The Adobe adapter comes last of the three |
| The libraries change under OpenGrip | Pinned commits, an update as a change of its own with the comparison run, and native adapters only on a settled API |
| A fourth copy of the tools appears | Section 8: each adapter uses the host library's tools. OpenGrip defines only the few types of its contract |
| Two ways to write a portable effect confuse authors | The documents name OpenGrip's API for new effects and the shim for existing ones |
