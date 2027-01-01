# 2026-12-31 (v2.3)

Rebirth

- Peripheral defocus intensity and radius, and chromatic aberration intensity, are continuous runtime sliders. The
  compiled shader variants (defocus 25/50/75/100, chromatic aberration on/off, in 8 and 16 taps) are gone: one
  shader per tap count reads the settings from the filter's own constants.
- Particle trail suppression slider.
- Native look: bloom, highlight gain and vignette are validated one by one; first signature match is hooked and
  logged; failed installs are retried; vignette drives the standard and lens fields; bloom offset is checked against
  Unreal's default bloom sizes; offsets are configurable; diagnostics and a log dump in the overlay.
- Settings: new keys `PeripheralDefocusRadius`, `ChromaticAberrationIntensity`, `ParticleTrailSuppression`,
  `[NativeLook] VignetteTarget`, and the offset keys. Old keys keep loading.
