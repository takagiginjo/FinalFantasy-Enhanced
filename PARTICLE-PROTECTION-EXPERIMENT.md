# Rebirth particle protection — experimental

This branch adds a first-pass screen-space Mako/VFX guard to `quality_blur.hlsl`.

## What it does

- Keeps strongly detected luminous green/cyan pixels at the center of the shutter gather sharp.
- Softly removes detected green/cyan energy pixels from neighboring shutter taps so they are not smeared into the background.
- Adds no render pass, render target, history buffer, or extra game-resource interception.
- Leaves the existing velocity/depth rejection, sample counts, camera/object motion handling, and CA/defocus variants intact.

## Important limitation

The game does not expose a particle-object ID or Unreal material/emitter flag to this ReShade pass. The first iteration therefore uses a conservative color-space heuristic for bright, saturated green/cyan energy effects. It is not a true Mako-only mask and may also protect some similarly colored highlights or scenery. It cannot guarantee protection for particles with different colors.

## Test checklist

1. Compare the same Mako particle scene with protection branch and the current stable branch.
2. Check particle cores and halos during camera pans and character movement.
3. Check green foliage, cyan UI-adjacent effects, Cloud's weapon glow, and other bright highlights for false positives.
4. Confirm character/world blur, silhouette rejection, depth handling, CA, and peripheral defocus are unchanged.
5. Test both 8-tap and 16-tap variants, including the combined CA/defocus variants.

This is source-level experimental work. A successful CI build confirms compilation only; gameplay validation is still required before merging or publishing.
