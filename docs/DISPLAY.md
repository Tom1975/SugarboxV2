[← SugarboxV2](../README.md)

# Display

## Smooth scrolling: G-Sync / FreeSync

A CPC does not run at 60 Hz. Its standard frame lasts 19,968 µs, about 50.08 Hz, and a CRTC program can choose another
rate. On a fixed 60 Hz screen, frames are repeated and scrolling stutters.

In **G-Sync** mode the emulated machine sets the pace:

- each frame is shown when the emulated monitor ends it, evenly spaced;
- a screen with a variable refresh rate (G-Sync, FreeSync) refreshes at that moment;
- the sound is resampled to follow, by 0.5% at most, which is not audible.

| Frontend | Where |
|----------|-------|
| Qt | **Controls → Speed → GSync** |
| SDL | Default mode; **G-Sync / FreeSync** in the speed menu, or `--speed gsync` |

Without such a screen, use **VSync** or **Sound**. Variable refresh often needs full screen (F1 in Qt, Alt+Enter in SDL),
depending on the driver settings.

## CRT shaders

SDL frontend, on Vulkan (MoltenVK on macOS) or Direct3D 12. The same picture with the four presets:

<table>
<tr>
<td><img src="screenshots/shader_sharp.png" width="400" alt="Sharp preset"></td>
<td><img src="screenshots/shader_scanlines.png" width="400" alt="Scanlines preset"></td>
</tr>
<tr>
<td><b>Sharp</b>: the pixels, no effect.</td>
<td><b>Scanlines</b>: the lower half of each line darkened.</td>
</tr>
<tr>
<td><img src="screenshots/shader_ctm644.jpg" width="400" alt="CTM644 preset"></td>
<td><img src="screenshots/shader_gt65.jpg" width="400" alt="GT65 preset"></td>
</tr>
<tr>
<td><b>CTM644</b>: the colour monitor. Shadow mask, spot of the beam, slight misconvergence, curved glass.</td>
<td><b>GT65</b>: the green monitor. No mask, and a phosphor that keeps the light of the previous frames.</td>
</tr>
</table>

Close up, in the same order:

<img src="screenshots/shader_closeup.png" width="800" alt="Close-up of the four presets">

Every value can be changed in **Settings → Display**, with a live preview:

| Setting | |
|---------|---|
| Beam | Pixel lines, or a gaussian spot that grows with the brightness |
| Convergence | Red and blue beams shifted from the green one |
| Mask | Aperture grille, shadow mask or slot mask; strength and pitch |
| Tube | Curvature, corners, vignetting |
| Phosphor | Persistence; monochrome green screen |
| Light | Gamma of the tube and of the screen, brightness |

**Shift+F12** saves the picture as shown, shaders included; **F12** saves the plain one.

The shaders are in [`SugarboxSDL/shaders`](../SugarboxSDL/shaders) (HLSL, compiled by `compile_shaders.py`).
