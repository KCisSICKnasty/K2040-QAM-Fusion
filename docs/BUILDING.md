# Building QAM Fusion

The normal build needs a Windows x64 toolchain and a Fusion Framework DLL from an authorized installation. The project does not include that DLL, the Runtime Database, or game files.

## Requirements

- Python 3
- `clang-cl`, `lld-link`, `llvm-readobj`, and `patch`
- MSVC toolset 14.44.35207
- Windows SDK 10.0.26100.0
- The dependency source trees listed in `scripts/rd/dependency-pins.json`
- A compatible Fusion Framework DLL

Extract each pinned dependency into its own named folder under one directory. The build checks the files against the hashes in the pin list. Do not edit the pins to bypass a failed check.

Use a new output directory outside this repository. For the experimental NG/AE build, run:

```sh
python3 scripts/build-fusion-rd.py \
  --dependencies /path/to/extracted-dependencies \
  --msvc-sdk /path/to/MSVC-and-Windows-SDK \
  --fusion-dll /path/to/FusionFramework.dll \
  --output /path/to/new-build \
  --owner-modern-qa
```

To make an install archive after a successful build, run:

```sh
python3 scripts/package-fusion-rd.py \
  --build /path/to/new-build \
  --dependencies /path/to/extracted-dependencies \
  --output /path/to/new-package.zip \
  --release
```

The `--release` option labels AE support as experimental. It does not certify game compatibility. The archive contains the QAM plugin, instructions, and license notices. Keep the build directory, SDK files, and dependency sources out of Git.
