# FF7 Rebirth 2.1 — Lens & Optics experiment

This is a reversible experimental branch based on `ff7-rebirth`.

## Changes
- Increased radial chromatic aberration offset from 0.003 to 0.006.
- Expanded peripheral defocus coverage (smoothstep 0.24–0.62 instead of 0.30–0.68).
- Increased the four-sample defocus footprint from 1.35 to 2.0 pixels and blend weight from 0.65 to 0.72.
- Updated the add-on version label to 2.1 Experimental.
- Enabled the existing Windows build workflow for this branch.

## Deliberate non-changes
- No changes to VMB velocity decoding, masks, depth rejection, shutter integration, tap counts, or pipeline selection.
- No changes to the native vignette hook.

## Important
This is a shader-tuning snapshot, not a completed live-radius-controls implementation. The defocus and CA values are currently shader constants; the existing GUI toggles still enable/disable those effects, but do not expose continuous radius/intensity sliders yet. The native vignette control remains intensity-only. Build and in-game validation are required before treating this as a release.
