# Final Fantasy VII Rebirth — Vector Motion Blur

**Vector Motion Blur** is our cross-game family of centered velocity-based camera and per-object motion blur shaders. Each port retains game-specific velocity decoding and integration. See the [reference library](https://github.com/takagiginjo/Shader-References) for lineage.

> **Status: Stable — tested in-game by the maintainer.** Use the tested build; development snapshots and experimental revisions may require separate validation.

## Downloads

- [Releases](https://github.com/takagiginjo/FF7Rebirth-MB/releases) — published packages, when available.
- [Successful GitHub Actions build](https://github.com/takagiginjo/FF7Rebirth-MB/actions/runs/45812984395) — artifact `FF7Rebirth-CameraMotionBlur`. Sign in to GitHub to download the ZIP, then extract it before installation. Workflow success confirms compilation, not independent gameplay validation of that exact binary.
- [ReShade 6.8.0](https://github.com/crosire/reshade/releases/tag/v6.8.0) — use the installer with full add-on support.


Release cleanup of the user-tested v1.9 velocity-contract candidate. The active compute and pixel shaders are unchanged. The custom 32-tap renderer retains camera and object velocity handling, depth rejection, near-distance attenuation, and native fallback. Both validated pixel shader variants must be recognized before the quality path is activated.

## Installation
1. Install ReShade 6.8.0 with full add-on support for the game (Direct3D 12).
2. Back up and remove the previous motion blur add-on. Install only one copy of `FF7RebirthCameraMotionBlur.addon` alongside ReShade.
3. Keep the game's Motion Blur setting enabled. Open ReShade's Add-ons tab and expand Vector Motion Blur.
4. Restart the game after changing the renderer (Use this add-on's blur).

## Settings
Peripheral defocus, its radius and chromatic aberration are runtime sliders (0–100%), applied at once with no restart. Defocus **intensity** scales the softening; **radius** is the size of the clear centre (0 softens from the middle of the screen, 100 only the far corners, 50 is the old fixed size); chromatic aberration is a strength slider (50 is what the old on/off switch did, 100 twice that). The values reach the filter shader through the filter's own constants: the add-on writes them into two vectors the replacement filter does not read, just before its draw, with a magic number so the effects stay off if that write ever fails. Existing `PeripheralDefocus` values load unchanged (the old on value 1 still means 100%); `ChromaticAberration=1` loads as 50%. New keys: `PeripheralDefocusRadius`, `ChromaticAberrationIntensity`, `ParticleTrailSuppression`.

**Particle trail suppression** (0–100%, default 35) limits the smears particles get from the camera blur. Particles are drawn after the depth buffer, so the blur takes them for the background behind them and drags them along the camera's motion. This keeps bright specks crisp and stops them streaking over their surroundings. Higher values also tame bright lights and glints inside the blur; 0 is off.

New configuration defaults: Enabled, custom renderer, Motion blur 100%, Overall scale 70%, Maximum blur length 2%, Keep near things sharp 0 m. Existing configuration values are respected. Advanced diagnostics retains velocity visualization and sharp-zone testing; leave both off for gameplay. In quality mode Enabled off zeros shutter rather than unloading the pipeline.

## Build
Upload the complete source tree including `.github/workflows/build.yml` to GitHub and run Build FF7 Rebirth Camera Motion Blur. Download the v2.2 experimental artifact. Local Windows builds can use `build.ps1` with a ReShade 6.8.0 recursive checkout and DXC. The workflow fetches DXC's latest release as in v1.9.

## Changes since v1.9
- Removed shader inventory, bytecode dumping and capture-only pipeline creation callback.
- Removed one-time diagnostic CPU constant-buffer reads; reduced periodic logging frequency.
- Moved visual debugging and counters into Advanced diagnostics; retained validation, fallback and diagnostics for troubleshooting.
- Updated fresh-install defaults and version labels; preserved existing settings keys and shader code.

## Validation and limitations
v1.9 was tested in gameplay by the project tester. This release cleanup has not been compiled or run on Windows. Verify both quality PSO variants, camera and object blur, HUD, transitions and long sessions before public release. Shader Injector particle/noise behavior is outside this release's scope; disabling blur via its checkbox is not a full unload test.

Credits: original FF7 Remake motion blur work and Rebirth adaptation by Claude with the project tester; Rebirth reverse engineering, renderer iterations and release cleanup collaboratively developed with ChatGPT. Unused reference shaders have been removed from the current source tree. No license was supplied in the source archive; clarify distribution permissions before public release.

## Troubleshooting

Install only one version of this add-on at a time. If the effect does not appear, confirm ReShade was installed with full add-on support and check `ReShade.log`. Include the game version, GPU, add-on build and relevant logs when reporting issues.

## Unified controls
Vector Motion Blur panel: fixed 32 taps in the custom renderer; existing strength/scale, length, and near-camera protection retain their saved values. Maximum blur length is 1–3% of screen height (native fallback behavior may differ). This revision changes sampling count and UI; compilation and gameplay need validation.

## Native Look experiment
Independent optional overrides for native BloomIntensity, highlight color gain (W scalar), and vignette. Default disabled. 100 means absolute native value 1.0, not a multiplier. Enable a checkbox and adjust its live slider. The hook installs when needed.

Changes in this version, for Rebirth: each setting is validated and applied on its own (before, one implausible value stopped all three); the signature scan hooks the first match, as FF7RebirthFix does, and logs how many there were; a failed scan is retried; the vignette drives both of Rebirth's vignette fields (`VignetteIntensity`, which is what Remake's slider drives, and `LensVignetteIntensity`), selectable in the overlay (`VignetteTarget` 0 lens, 1 standard, 2 both, default both); the bloom field is checked against Unreal's default bloom sizes right behind it and moved if the layout has shifted. Offsets can be set in `ReShade.ini` under `[NativeLook]` as decimal numbers (`BloomOffset`, `HighlightOffset`, `VignetteOffset`, `VignetteStdOffset`). The overlay shows the hook state, the signature matches, the last values seen at each offset and how often each was written, and has a button that writes the floats around each offset to the log. Source references and license in NATIVE-LOOK-NOTICE.txt.
