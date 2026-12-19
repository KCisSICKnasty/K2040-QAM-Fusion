# Third-party notices

QAM is licensed under GPL-3.0. The full license is in [LICENSE](LICENSE).

The OMOD resolver in `src/OmodTargetResolver.cpp` adapts an approach from [BaseNPCSwapper](https://github.com/mraggi/BaseNPCSwapper), reviewed at commit `6a5d0351123333ee013d800531b500a6ef0d6c77`. BaseNPCSwapper is licensed under GPL-3.0.

The build uses CommonLibF4RD and other external libraries. Their versions, source hashes, and license details are listed in [`scripts/rd/dependency-pins.json`](scripts/rd/dependency-pins.json). The build also uses Fusion Framework headers and Dear ImGui headers. The build script includes the required notices in the install archive.

This repository does not include the Fusion Framework DLL, Runtime Database files, Fallout 4 files, or Windows SDK files. Keep the applicable upstream notices with any binary release, and make the corresponding source available under its license.
