#pragma once

#include <SDL3/SDL.h>

#include "ShaderSettings.h"

// Display shaders (shaders/*.hlsl, compiled into shaders/compiled by compile_shaders.py) :
// - pass 1 (phosphor), once per emulated frame, at the size of the picture : linear light, spot along the
//   line, persistence of the phosphor (two textures, the history) ;
// - pass 2 (crt), each time the window is drawn, in the rectangle of the picture : geometry, beam across the
//   lines, convergence, mask, display gamma.
// SPIR-V (Vulkan) and DXIL (Direct3D 12) : with another backend IsReady() is false, the display blits.
class CrtRenderer
{
public:
   ~CrtRenderer() { Shutdown(); }

   bool Init(SDL_GPUDevice* device, SDL_GPUTextureFormat target_format, int width, int height);
   void Shutdown();
   bool IsReady() const { return crt_pipeline_ != nullptr; }

   // New emulated frame (source : the picture, sampled) : pass 1. Outside a render pass.
   void Phosphor(SDL_GPUCommandBuffer* command_buffer, SDL_GPUTexture* source, const ShaderSettings& settings);
   // Pass 2, in render_pass, in the viewport x, y, w, h (pixels of the target)
   void Draw(SDL_GPUCommandBuffer* command_buffer, SDL_GPURenderPass* render_pass, float x, float y, float w, float h,
      const ShaderSettings& settings, bool smooth);
   // The history starts again (machine reset, preset changed)
   void ClearHistory() { history_valid_ = false; }

   // Point of the picture (u, v in 0..1) -> point of the emulated picture, as pass 2 draws it (curvature).
   // False if the point shows no picture.
   static bool ToSource(const ShaderSettings& settings, float u, float v, float& source_u, float& source_v);

private:
   SDL_GPUDevice* device_ = nullptr;
   int width_ = 0;
   int height_ = 0;
   SDL_GPUGraphicsPipeline* phosphor_pipeline_ = nullptr;
   SDL_GPUGraphicsPipeline* crt_pipeline_ = nullptr;
   SDL_GPUTexture* history_[2] = {};
   int current_ = 0;
   bool history_valid_ = false;
   SDL_GPUSampler* nearest_ = nullptr;
   SDL_GPUSampler* linear_ = nullptr;
};
