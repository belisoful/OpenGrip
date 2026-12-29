# Trial

Five effects, each with one source for FxPlug, OpenFX and After Effects. The findings are in [`Docs/Trial.md`](../Docs/Trial.md).
Nothing here ships.

| Folder | Holds |
| --- | --- |
| `include` | The author API of the trial, over the API of AEGrip that all three libraries offer |
| `hosts` | What each host adds |
| `effects` | The effects |
| `cases` | The values, times, sizes, clicks and drags that each effect is rendered with |
| `runners` | One program for each library's mini host. It stores the frames |
| `tools` | The comparison of the frames |
| `app` | The parts of an FxPlug app that CMake builds |

It needs a Mac with Xcode, CMake, Ninja, the FxPlug SDK, the After Effects SDK in `AEGrip/local`, and checkouts of the
repositories in `pins.txt` next to this one. OfxGrip-Examples is private, and only the frames of the originals need it.

```bash
Trial/setup.sh          # copies the pinned commits into build/libraries
Trial/build-fxgrip.sh   # builds FxGrip and its adapter
Trial/build.sh OFX
Trial/build.sh AE
Trial/build.sh FXPLUG
Trial/run.sh            # renders every case and compares; a few seconds
```

`ninja -C build/FXPLUG trial_app` builds the app. Opening it registers the trial's effects in Final Cut Pro and Motion.
