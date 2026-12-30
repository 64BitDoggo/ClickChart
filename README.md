# ClickChart

A Geometry Dash 2.2081 mod for Geode 5.11.2. It records macros in practice mode, plays them back, and turns them into a rhythm-game chart that you click along to.

## Get the .geode file

**With GitHub (nothing to install)**

1. Make a new GitHub repository and upload everything in this folder, including the hidden `.github` folder.
2. Open the repository's **Actions** tab and wait for **Build Geode Mod** to finish.
3. Download **Build Output** and unzip it to get the `.geode` file.
4. In the game, open Geode, choose **Install from file**, pick the file and restart.

**On your own PC**

Install Visual Studio with C++, CMake, and the Geode CLI and SDK (https://docs.geode-sdk.org/getting-started), then run `geode build` in this folder.

## Use it

Pause any level and press **Macro**.

| Button | What it does |
|---|---|
| Record | Restarts the level and records you. Works in normal and practice mode. |
| Playback | The macro plays the level. |
| Interactive | The macro plays the level while your own clicks play the chart. |
| Off | Normal game. |

1. Press **Record**, then turn on practice mode.
2. Set your speedhack and beat the level. When you die, the inputs after your last checkpoint are erased.
3. At the end the macro saves itself and recording stops.
4. Leave practice mode, set speed back to 1x and run **Playback** once to check it.
5. Press **Interactive** and click along.

Leaving practice mode before the end restarts the level and clears the recording. What you had is saved as "(unfinished)".

## Mega Hack and other mods

- **Speedhack:** use any speed. Inputs are stored by physics step, not by time.
- **Keep these off while recording and playing:** TPS or physics bypass, Click Between Frames, and any other macro bot. They change the physics steps or inject inputs of their own.

## Your own click sounds

Press **Folder** in the menu and put `.wav`, `.ogg` or `.mp3` files in `clicks`. Names must start with `click` or `release`, such as `click1.wav`. One is picked at random each time. Re-enter the level to load them.

If a microphone records your real mouse, turn off **Sound on My Clicks** in the settings.

## Good to know

- Playback and Interactive runs never save progress or count as completions.
- Macros start from the beginning of the level, so play them without a start position.
- Files are JSON, laid out like the GDR format that other bots use.
- If a macro drifts, look for random triggers first. The mod restores the random seed, but visual effects may use the same random numbers.

## Code

- `src/core`: recording, playback, chart and scoring. No game code. Run the tests with `g++ -std=c++20 -Isrc tests/core_tests.cpp -o core_tests && ./core_tests`
- `src/game`: hooks, menu, drawing, sounds and files.

This code was written by AI. The Geode Index does not accept mods that are mostly AI-written, so keep this one for your own use.
