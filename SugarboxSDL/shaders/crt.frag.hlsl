// Pass 2, at the resolution of the window : the face of the tube, from the linear light of pass 1.
// - geometry : the curved face (barrel distortion, the formula of CrtGeometry::ToSource on the CPU side, used
//   to place the mouse), rounded corners, the darker edges of the tube (vignetting) ;
// - beam : either pixel lines (each line of the CPC drawn as a band, its lower half darkened : the old
//   scanlines of Sugarbox), or the spot of the beam : a gaussian across the line, wider when it is brighter
//   (the brighter the beam, the more current, the larger the spot) ;
// - convergence : the red and blue beams shifted from the green one ;
// - mask : the holes of the shadow mask (delta triads), an aperture grille or a slot mask, in pixels of
//   the window, the brightness kept on average ;
// - the light is encoded for the screen (display gamma).

cbuffer Params : register(b0, space3)
{
   float4 source_size;  // width, height, 1 / width, 1 / height (history)
   float4 geometry;     // x : curvature, y : corner radius (fraction of the height), z : vignetting, w : beam (0 : pixel lines, 1 : spot)
   float4 beam;         // x : sigma of a dark spot, y : sigma of a bright spot (in lines), z : brightness of the darkened half (pixel lines), w : gain
   float4 mask;         // x : type (0 none, 1 aperture grille, 2 shadow mask, 3 slot mask), y : strength, z : pitch (pixels), w : display gamma
   float4 convergence;  // xy : red beam, zw : blue beam (texels)
   float4 output;       // xy : size of the picture (pixels)
};

[[vk::binding(0, 2)]] Texture2D history : register(t0, space2);
SamplerState history_sampler : register(s0, space2);

// Same formula as CrtGeometry::ToSource (SDLDisplay.cpp)
float2 ToSource(float2 uv)
{
   float2 c = uv * 2.0 - 1.0;
   c *= 1.0 + geometry.x * c.yx * c.yx;
   return c * 0.5 + 0.5;
}

// One gun : the light of the line 'row' at abscissa x (texels)
float Sample(float x, float row, int channel)
{
   const float2 at = float2(x * source_size.z, (row + 0.5) * source_size.w);
   return history.SampleLevel(history_sampler, at, 0.0)[channel];
}

float Gun(float2 at, int channel)
{
   if (geometry.w < 0.5)
   {
      // Pixel lines : the line under the point, its lower half darkened
      const float row = floor(at.y);
      const float value = Sample(at.x, clamp(row, 0.0, source_size.y - 1.0), channel);
      return (at.y - row < 0.5) ? value : value * beam.z;
   }
   // Spot : the two nearest lines, a gaussian across each one
   const float y = at.y - 0.5;
   const float row = floor(y);
   const float f = y - row;
   const float upper = Sample(at.x, clamp(row, 0.0, source_size.y - 1.0), channel);
   const float lower = Sample(at.x, clamp(row + 1.0, 0.0, source_size.y - 1.0), channel);
   const float sigma_upper = lerp(beam.x, beam.y, saturate(upper));
   const float sigma_lower = lerp(beam.x, beam.y, saturate(lower));
   return upper * exp(-0.5 * f * f / (sigma_upper * sigma_upper))
      + lower * exp(-0.5 * (1.0 - f) * (1.0 - f) / (sigma_lower * sigma_lower));
}

float3 Mask(float2 pixel)
{
   const int type = (int)(mask.x + 0.5);
   if (type == 0 || mask.y <= 0.0) return 1.0;
   const float pitch = max(mask.z, 1.0);
   const float dark = 1.0 - mask.y;
   float x = pixel.x;
   if (type == 2)
   {
      // Delta triads : every other row of holes shifted by half a triad
      const float row = floor(pixel.y / (pitch * 0.5));
      x += fmod(row, 2.0) * pitch * 0.5;
   }
   const int phosphor = (int)fmod(floor(x / (pitch / 3.0)), 3.0);
   float3 m = dark;
   m[phosphor] = 1.0;
   if (type == 3)
   {
      // Slots : a dark bar every pitch rows, shifted by half a pitch on every other triad
      const float column = floor(pixel.x / pitch);
      const float y = pixel.y + fmod(column, 2.0) * pitch * 0.5;
      if (frac(y / pitch) > 0.8) m = dark;
   }
   // Average brightness kept
   return m * 3.0 / (1.0 + 2.0 * dark);
}

float4 main(float2 uv : TEXCOORD0, float4 position : SV_Position) : SV_Target0
{
   const float2 s = ToSource(uv);
   if (s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0) return float4(0.0, 0.0, 0.0, 1.0);

   // Rounded corners, in pixels of the picture
   const float2 size = output.xy;
   const float radius = geometry.y * size.y;
   const float2 from_edge = min(s, 1.0 - s) * size;
   float corner = 1.0;
   if (radius > 0.0 && from_edge.x < radius && from_edge.y < radius)
   {
      const float d = length(radius - from_edge);
      corner = saturate(radius - d + 0.5);
   }
   const float2 edge = s * (1.0 - s) * 4.0;   // 1 at the centre
   const float vignetting = (geometry.z > 0.0) ? pow(saturate(edge.x * edge.y), geometry.z) : 1.0;

   const float2 at = s * source_size.xy;
   float3 light;
   light.r = Gun(at + convergence.xy, 0);
   light.g = Gun(at, 1);
   light.b = Gun(at + convergence.zw, 2);
   light *= Mask(position.xy) * beam.w * vignetting * corner;
   return float4(pow(saturate(light), 1.0 / mask.w), 1.0);
}
