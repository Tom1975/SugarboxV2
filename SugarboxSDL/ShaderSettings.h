#pragma once

// Display shaders of the SDL frontend (CrtRenderer) : the tube of the monitor drawn over the emulated picture.
// A preset fills every value ; a value changed by hand makes the preset "Custom".
struct ShaderSettings
{
   enum Preset { PRESET_SHARP, PRESET_SCANLINES, PRESET_CTM644, PRESET_GT65, PRESET_CUSTOM, PRESET_COUNT };
   // Pixel lines : each line of the CPC a band, its lower half darkened. Spot : the gaussian spot of the beam.
   enum Beam { BEAM_PIXELS, BEAM_SPOT };
   enum Mask { MASK_NONE, MASK_APERTURE, MASK_SHADOW, MASK_SLOT };

   Preset preset = PRESET_SHARP;

   // Beam
   Beam beam = BEAM_PIXELS;
   // Pixel lines : brightness of the darkened half (percent)
   int scanline_brightness = 100;
   // Spot : sigma across the line of a dark and of a bright spot (in lines)
   float spot_dark = 0.25f;
   float spot_bright = 0.45f;
   // Spot along the line and bandwidth of the video amplifier : sigma in pixels of mode 2 (0 : sharp)
   float spot_width = 0.0f;
   // Convergence : red and blue beams shifted from the green one (pixels of mode 2, lines)
   float red_x = 0.0f, red_y = 0.0f, blue_x = 0.0f, blue_y = 0.0f;

   // Tube
   Mask mask = MASK_NONE;
   int mask_strength = 0;       // percent
   float mask_pitch = 3.0f;     // pixels of the window, one triad
   int curvature = 0;           // percent
   int corner = 0;              // radius, percent of the height
   int vignetting = 0;          // percent
   // Phosphor : time constant of the light after the beam (ms, 0 : none)
   float persistence = 0.0f;
   // Monochrome monitor : the luminance of the colour, in the colour of its phosphor
   bool monochrome = false;

   // Light
   float crt_gamma = 1.0f;      // video signal -> light of the tube
   float display_gamma = 1.0f;  // light -> the screen of the PC
   int brightness = 100;        // percent

   // The values of a preset (PRESET_CUSTOM : unchanged)
   static ShaderSettings FromPreset(Preset preset);
   static const char* PresetName(Preset preset);
   // The scanlines of the former settings (Scanlines, ScanlineBrightness)
   static ShaderSettings FromScanlines(bool on, int brightness);
};

inline ShaderSettings ShaderSettings::FromPreset(Preset preset)
{
   ShaderSettings s;
   s.preset = preset;
   switch (preset)
   {
   case PRESET_SCANLINES:
      s.scanline_brightness = 60;
      break;
   case PRESET_CTM644:
      // Colour monitor of the CPC : shadow mask tube (delta triads), short persistence phosphors (P22)
      s.beam = BEAM_SPOT;
      s.spot_dark = 0.22f;
      s.spot_bright = 0.42f;
      s.spot_width = 0.6f;
      s.red_x = 0.25f;
      s.blue_x = -0.25f;
      s.mask = MASK_SHADOW;
      s.mask_strength = 30;
      s.mask_pitch = 3.0f;
      s.curvature = 4;
      s.corner = 3;
      s.vignetting = 15;
      s.persistence = 1.0f;
      s.crt_gamma = 2.4f;
      s.display_gamma = 2.2f;
      s.brightness = 115;
      break;
   case PRESET_GT65:
      // Green monitor : no mask, long persistence green phosphor
      s.beam = BEAM_SPOT;
      s.spot_dark = 0.25f;
      s.spot_bright = 0.45f;
      s.spot_width = 0.7f;
      s.curvature = 4;
      s.corner = 3;
      s.vignetting = 15;
      s.persistence = 12.0f;
      s.monochrome = true;
      s.crt_gamma = 2.4f;
      s.display_gamma = 2.2f;
      s.brightness = 110;
      break;
   default:
      break;
   }
   return s;
}

inline const char* ShaderSettings::PresetName(Preset preset)
{
   static const char* const names[PRESET_COUNT] = { "Sharp (no effect)", "Scanlines", "CTM644 colour monitor",
      "GT65 green monitor", "Custom" };
   return (preset >= 0 && preset < PRESET_COUNT) ? names[preset] : names[PRESET_CUSTOM];
}

inline ShaderSettings ShaderSettings::FromScanlines(bool on, int brightness)
{
   ShaderSettings s = FromPreset(on ? PRESET_SCANLINES : PRESET_SHARP);
   if (on && brightness != s.scanline_brightness)
   {
      s.scanline_brightness = brightness;
      s.preset = PRESET_CUSTOM;
   }
   return s;
}
