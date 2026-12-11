// Pass 1, at the resolution of the emulated monitor (one texel per pixel of mode 2, one row per line) :
// - monochrome monitor (GT65) : the luminance of the CPC colour. The firmware numbers the 27 colours
//   9 G + 3 R + B, in the order of their brightness on the green monitor : weights 3, 9, 1 on the levels ;
// - the voltage of the video signal -> light of the tube : power law of the gun (crt gamma) ;
// - the spot of the beam and the bandwidth of the video amplifier : a gaussian along the line ;
// - the phosphor : light emitted after the frame, exp(-T / tau). The light seen during a frame is
//   S(n) = (1 - k) E(n) + k S(n - 1), k = exp(-20 ms / tau) : a still picture keeps its brightness.
// Output : linear light (RGBA16F), the history of the next frame.

cbuffer Params : register(b0, space3)
{
   float4 source_size;  // width, height, 1 / width, 1 / height
   float4 phosphor;     // x : k (0 : no persistence), y : sigma of the spot along the line (texels, 0 : none),
                        // z : crt gamma, w : monochrome (1)
   float4 tint;         // xyz : colour of the monochrome phosphor (linear), w : 1 when the history is valid
};

[[vk::binding(0, 2)]] Texture2D source : register(t0, space2);
SamplerState source_sampler : register(s0, space2);
[[vk::binding(1, 2)]] Texture2D history : register(t1, space2);
SamplerState history_sampler : register(s1, space2);

float3 Light(int2 texel)
{
   texel.x = clamp(texel.x, 0, (int)source_size.x - 1);
   float3 colour = source.Load(int3(texel, 0)).rgb;
   if (phosphor.w > 0.5)
   {
      colour = dot(colour, float3(3.0, 9.0, 1.0) / 13.0).xxx;
   }
   colour = pow(max(colour, 0.0), phosphor.z);
   return (phosphor.w > 0.5) ? colour * tint.xyz : colour;
}

float4 main(float2 uv : TEXCOORD0, float4 position : SV_Position) : SV_Target0
{
   const int2 texel = int2(position.xy);
   float3 light;
   const float sigma = phosphor.y;
   if (sigma < 0.05)
   {
      light = Light(texel);
   }
   else
   {
      // Gaussian on 9 texels, normalised
      light = 0.0;
      float total = 0.0;
      [unroll] for (int i = -4; i <= 4; i++)
      {
         const float weight = exp(-0.5 * (i * i) / (sigma * sigma));
         light += Light(texel + int2(i, 0)) * weight;
         total += weight;
      }
      light /= total;
   }
   if (tint.w > 0.5)
   {
      const float3 previous = history.Load(int3(texel, 0)).rgb;
      light = lerp(light, previous, phosphor.x);
   }
   return float4(light, 1.0);
}
