# Testing QAM

Use a backed-up or disposable save. Enable only one QAM plugin.

1. Open and close QAM with its shortcut. Confirm Escape or B also closes it.
2. Open Quick Attach Menu Settings and Menu Builder from Fusion MOD SETTINGS.
3. Apply an attachment to a weapon.
4. If the model does not update, switch to another weapon and back.
5. Check the weapon, ammunition, and loose-mod inventory before continuing.
6. Repeat once. Stop if a warning appears or the result is uncertain. Do not save until you have checked the game state.

For automated checks, run this from the repository folder:

```sh
python3 scripts/run-fusion-tests.py
```

These checks do not launch Fallout 4 and do not replace in-game testing. When reporting a problem, include your Fallout 4 and F4SE versions, QAM version, and a short description of what happened. Do not post save files or personal logs publicly without checking them first.
