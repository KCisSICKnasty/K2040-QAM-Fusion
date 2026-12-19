# Compatibility

Use a matching F4SE build for your Fallout 4 version. QAM also needs Fusion Framework 2.2.0 and a compatible Runtime Database installation.

| Fallout 4 version | Status |
| --- | --- |
| 1.10.163 (Old Gen) | Established baseline. |
| 1.11.240 (AE) | Experimental. The project owner tested this version and reported that it worked. |
| Other NG and AE versions | Experimental and unverified. |

A successful build or automated test does not prove that the plugin works in the game. Results can vary with other mods and game setups.

On modern runtimes, the weapon model may not refresh immediately after an attachment change. Switch to another weapon and back. QAM does not script an unequip/re-equip cycle for this refresh.
