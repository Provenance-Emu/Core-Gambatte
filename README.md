# Core-Gambatte

Static [Gambatte](https://github.com/pokemon-speedrunning/gambatte-core) engine
for Apple platforms, built for [Provenance](https://provenance-emu.com), the
multi-system emulator for iPhone, iPad and Apple TV
([App Store](https://apps.apple.com/us/app/provenance-app/id1596862805),
[source](https://github.com/Provenance-Emu/Provenance)). It plays Game Boy and
Game Boy Color games.

Provenance's Swift and Objective-C++ wrappers live in the Provenance repository.
This repository builds only the emulator engine: `libgambatte` and the audio
resampler from Gambatte's `common/` tree, which Provenance's bridge uses to turn
Gambatte's 2 MHz output into 48 kHz.

## Use

Add `https://github.com/Provenance-Emu/Core-Gambatte.git` at an exact version
and depend on the `libgambatte` product. Gambatte is C++, so include its headers
from C++ or Objective-C++:

- `<gambatte/gambatte.h>` (`gambatte::GB`), with `<gambatte/gbint.h>`,
  `<gambatte/inputgetter.h>`, `<gambatte/loadres.h>` and `<gambatte/pakinfo.h>`;
- `<gambatte/resample/resampler.h>` and `<gambatte/resample/resamplerinfo.h>`
  (`Resampler`, `ResamplerInfo`).

The `libgambatte` module (C++ only) covers all of them, for Objective-C++
(`@import libgambatte;` with `-fcxx-modules`) and Swift with C++
interoperability. Add `.linkedLibrary("c++")` to a target that includes the
headers instead.

The engine is built with `HAVE_STDINT_H`, so `gambatte::uint_least32_t` is
32 bits. The installed `gbint.h` always uses `<cstdint>`, so a consumer gets the
same type without defining anything; the old `INT_LEAST_32` and
`HAVE_STDINT_H` defines are no longer needed.

The host defines no engine symbols. For the buttons it passes
`setInputGetter` a function, `unsigned (void *context)`, and the context it is
called with (`smoke/main.cpp` has a minimal one); the context must stay valid
while the core runs. The function returns the pressed buttons as bits: A 0x01,
B 0x02, Select 0x04, Start 0x08, Right 0x10, Left 0x20, Up 0x40, Down 0x80. The
host loads ROMs and save states by file path and sets a save directory for
battery RAM.

Coming from v0.1.x, two things break: `gambatte::InputGetter` is no longer a
class to subclass, and save states from the old engine no longer load (battery
`.sav` files still do). Release this as a new minor version, not a patch.

| Platform | Minimum OS | Architectures |
| --- | --- | --- |
| iOS | 17 | arm64 device, arm64 and x86_64 simulator |
| tvOS | 17 | arm64 device, arm64 and x86_64 simulator |
| macOS | 14 | arm64 and x86_64 |
| Mac Catalyst | 17 | arm64 and x86_64 |
| visionOS | 1 | arm64 device and simulator |
| watchOS | 9 | arm64_32 device, arm64 and x86_64 simulator |

## Layout

- `gambatte/`: the engine, a submodule of
  [Provenance-Emu/gambatte-core](https://github.com/Provenance-Emu/gambatte-core)
  on its `Provenance-master` branch: upstream gambatte-core plus Provenance's
  RetroAchievements memory accessors and state-loading hardening.
  `engine.json`'s `revision` is the commit it builds.
- `engine.json`: source allowlist, compiler flags, exported headers.
- `smoke/main.cpp`: test program. It boots a generated Game Boy cartridge,
  checks the picture, the square-wave sound and the resampler, and checks that a
  loaded save state replays the same frames.

## Build and release

The build and release tooling is shared by every `Core-*` repository and lives
in [Provenance-Emu/.github](https://github.com/Provenance-Emu/.github/tree/main/scripts/core),
at the commit pinned in `.github/workflows/package.yml`.

1. Change the engine and `engine.json` together.
2. Merge to `master`. **Package XCFramework** builds every slice, links the
   test program for every architecture, runs it on macOS and again as a SwiftPM
   consumer, then releases that exact ZIP as the next patch version.

The release waits five minutes after the merge; a second merge in that time
cancels it and releases both together. A merge that changes only CI, docs or
`smoke/` releases nothing. For a minor or major version, run **Package
XCFramework** by hand on `master` with the tag (`vMAJOR.MINOR.PATCH`); later
merges count up from it. The first release, v0.1.0, needs this once.
Until a v0.2.0 tag exists, the next merge releases v0.2.0 instead of a patch.

The release commit points `Package.swift` at the new archive and carries the
tag. It sits on no branch, so `Package.swift` on `master` keeps naming an older
release; depend on a version tag, not on the branch.

## License

Gambatte is distributed under the GNU GPL version 2; see `gambatte/COPYING`,
which also ships inside the XCFramework.
