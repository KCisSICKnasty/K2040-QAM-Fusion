# K2040 Quick Attach Menu — Fusion

A Fallout 4 menu for changing weapon attachments, with a built-in Menu Builder.
This repository contains the Fusion version of Quick Attach Menu (QAM).

**AE support is experimental.** Fallout 4 AE 1.11.240 was tested by the project owner and reported to work. That test does not guarantee support on every setup or game version.

## Install

1. Install the release archive as a separate mod with your mod manager.
2. Disable any other Quick Attach Menu plugin. Do not run two QAM plugins together.
3. In Fusion MOD SETTINGS, open **Quick Attach Menu** for Settings or Menu Builder.

You need Fallout 4, its matching F4SE, Fusion Framework 2.2.0, and a compatible Runtime Database. These dependencies are not included.

The default menu shortcut is Mouse 4. If the weapon model does not update after an attachment change, switch to another weapon and back. This manual refresh is expected on modern runtimes.

Back up your save before testing. If QAM warns that an operation is uncertain, stop using the menu and do not save until you have checked the game state.

## Compatibility

- Fallout 4 1.10.163 (Old Gen): established baseline.
- Fallout 4 AE 1.11.240: experimental; owner-tested once.
- Other NG and AE versions: experimental and unverified.

See [compatibility details](docs/COMPATIBILITY.md), [testing steps](docs/TESTING.md), and the [build guide](docs/BUILDING.md).

## License

QAM is licensed under GPL-3.0. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
