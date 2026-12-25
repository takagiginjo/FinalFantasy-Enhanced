# Final Fantasy Enhanced

## Introduction

Independent graphical add-ons for the PC versions of the Final Fantasy VII remakes.

| Supported game | Graphics enhancements |
| --- | --- |
| [Final Fantasy VII Remake](https://github.com/takagiginjo/FinalFantasy-Enhanced/tree/ff7-remake) | Camera and object blur with adaptive rejection around hair and silhouettes; DLAA/DLSS and independent lens/lighting experiments. |
| [Final Fantasy VII Rebirth](https://github.com/takagiginjo/FinalFantasy-Enhanced/tree/ff7-rebirth) | Camera/object VMB, independent CA and defocus, bloom and vignette controls in enhanced iterations. |

Features vary by branch and build; successful compilation does not imply in-game validation. Experimental effects may need adjustment or fallback to native rendering.

## How to install

1. Back up your existing mod files and configuration. Close the game.
2. Download the package for your exact game and branch from [Releases](../../releases) or a successful [Actions build](../../actions). Extract the archive; do not install probe/debug artifacts.
3. Install [ReShade 6.8 with full add-on support](https://github.com/crosire/reshade/releases/tag/v6.8.0), where the selected package requires it. Only use add-ons where permitted (offline/single-player recommended).
4. Follow the game's package instructions for the exact directory. Remove previous versions of the same addon; preserve any required companion folders and DLLs. Only install the game-specific binary.
5. Launch and open the ReShade overlay (Home by default). Verify that the mod's panel appears before enabling effects.

An RTX GPU and a compatible separately obtained NVIDIA runtime are required for DLSS/DLAA, where offered; they are not requirements for standalone effects unless the selected build specifically says so.

Remake: keep `00-FF7Remake-CameraBlur.addon64` naming where packaged. Rebirth: use the matching `FF7RebirthCameraMotionBlur.addon` in the ReShade addon directory; keep native Motion Blur enabled. Do not mix Remake and Rebirth builds or duplicate addons.

## Menus and sliders

Vector Motion Blur: shutter/intensity, sample preset (8/16 on adaptive versions), and rejection. Independent CA/defocus and optional bloom/vignette controls; use only controls present in your version. Start with neutral lens settings and the lower sample preset where offered.

## Acknowledgements

Original FF7 Remake motion blur work and Rebirth adaptation credited to Claude and the project tester in the Rebirth source README; subsequent renderer iterations developed collaboratively with ChatGPT. Thanks to Luma shader documentation and ReShade contributors. The old Rebirth source archive did not supply a license; verify redistribution rights before public packaging.

Thanks to [crosire and the ReShade contributors](https://github.com/crosire/reshade) and the maintainers of the underlying SDKs. Custom rendering and testing by the Enhanced project, with AI-assisted development. All upstream credits and license notices remain applicable. Unofficial community mods.

