# The Trial

Date: 2026-12-29. This is the result of steps 1 and 2 of section 11.3 of [the plan](Plan.md). The code is in
[`Trial`](../Trial). It shows whether one source can serve every host, and it does not ship.

## Result

One source of each of the five effects builds for FxPlug, OpenFX and After Effects without a change, and gives the
frames of the original in the mini host of each library. All 123 comparisons pass.

| Effect | Shows | Largest difference from the original, float |
| --- | --- | --- |
| Vignette | A Slang kernel on the CPU and the GPU, 8 bits, tiles, half size | 0.0000004 |
| Wipe | A transition, its second image, an angle | 0.00000006 |
| CircleUI | Drags on handles over the image | 0 |
| BrightnessAnalysis | An analysis of 240 frames, forward and backward, and a kernel that reads its records | 0.000025 |
| Title | Text, a point, a color, keyframes from a button, a text control | 0.00000006 |

With 8 bits the largest difference is 0.0065, which is under two steps of 255.

A sixth effect, `Later`, has no original. It changes a parameter from a thread after the click has returned.

## Not shown

- **No real host ran anything.** Final Cut Pro, Motion, Resolve, After Effects and Premiere Pro were not opened.
- Premiere's side of AEGrip's mini host was not used.
- Only the Mac was built. Windows, Linux, CUDA and OpenCL were not.
- The FxPlug test host has no analysis of its own. The trial's runner sends the frames as FxPlug's headers describe it.
- FxPlug's runner cannot tell whether the adapter ran a kernel on the GPU.
- The text control is made and drawn on each host. No test types into it.

## Answers to the open points

### The form of the C++ API

The form of the plan holds. An effect has at most seven hooks: `setup`, `declare`, `changed`, `overlay`, `prepare`, `render`,
and the pass of an analysis. The five effects have 41 to 82 lines, and the originals have 44 to 112.

- **A typed handle for each parameter works.** `declare` gives a `NumberParam` or a `PointParam`, and `value(handle)`
  returns the right type in OpenGrip's units.
- **One place converts the units.** No effect names a host's direction of y, sign of an angle, or kind of alpha.
- **`prepare` has a useful default.** It asks for the inputs of the effect's kind. Three of the five effects write no `prepare`.
- **A transition is a kind of effect.** `progress()` and `kNext` are enough. On every host of the trial, the
  progress is a parameter and the second image an image parameter. The native OpenFX adapter must offer the transition
  context, where the host drives the progress. This route does not have it.
- **A group needs two numbers**, because an Adobe project stores its end.

### `postChange`

`post(effectId, change)` works from any thread. The change gets the setters, as `changed` does.

| Host | When the change runs |
| --- | --- |
| FxPlug | At once |
| OpenFX, on this route | With the user's next change of the effect |
| After Effects | With the user's next change of the effect |

A waiting change is in memory only. It is lost when the project closes first, so the API document must say so, and an author
must not keep a result in it alone. The native OpenFX adapter can run the change at once, but Resolve does not save such
a write on its Edit and Color pages, so waiting stays the safe rule there.

### An analysis that ends later

An analysis is a pass plus a posted change. `startAnalysis` returns on every host, and the author's code is the same.

- OpenFX and After Effects run the pass inside the click.
- FxPlug sends the frames after the click. The pass keeps its records, and at the end `post` writes them into the instance state.

FxGrip's AEGrip adapter refuses a pass. The trial adds it from outside with 140 lines in `Trial/hosts/fxplug.mm`, without a
change in FxGrip. The first frame counts as 0 from the start of the range that the host sends. A trimmed clip needs a live
test, because its range can start later.

### Where a control goes

The adapter picks the place from the type of the parameter, and the author writes nothing.

| Host | Place of the text control |
| --- | --- |
| FxPlug | A view in the inspector row |
| OpenFX | The host's own text field |
| After Effects | A row in the Effect Controls panel |

### An FxPlug app built by CMake

CMake builds the app, the plug-in bundle in it, and the frameworks, and signs them for local use. The signature is valid
and the property lists are correct. No Xcode project is needed. The bundle was not registered or loaded by a host, so step 4 must
do that first. FxGrip itself still comes from its Xcode project.

## Findings for the adapters

1. **Keys do not become OpenFX names on this route.** OfxGrip's AEGrip adapter names the parameters `p1`, `p2`. Section 4.3 of
   the plan wants the keys, so projects need the native OpenFX adapter from the first release on. A change of names
   later would lose the saved values.
2. **Keyframes keep their exact time.** The Title of OfxGrip places a key at a tenth of the clip, also between two frames.
   Rounding to a frame changed the fade by 0.3 percent. OpenGrip does not round.
3. **OfxGrip's mini host states a partial window as the whole image.** `RenderRequest::window` sets the region of
   definition to the window (`minihost/MiniHost.cpp:2248` at `fede742`), and an effect that depends on the position then draws
   another picture. `tileSize` states it correctly, and the trial uses it. OfxGrip reports a fix that is not pushed yet. The
   trial keeps `tileSize` until its pin moves to a commit with the fix.
4. **An unsigned build of FxGrip holds a BEFoundation whose signature does not verify.** This is no fault of FxGrip. Its project
   removes the headers of the embedded copy and then signs it again, and `Trial/build-fxgrip.sh` turns signing off with
   `CODE_SIGNING_ALLOWED=NO`. The trial's app replaces that copy. A build with signing on, or signing BEFoundation first
   and then FxGrip, makes this unnecessary.

## Running it

[`Trial/README.md`](../Trial/README.md) has the steps.
