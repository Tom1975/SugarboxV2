#include "CrtRenderer.h"

#include <cmath>

#include "shaders/compiled/crt_frag.dxil.h"
#include "shaders/compiled/crt_frag.spv.h"
#include "shaders/compiled/fullscreen_vert.dxil.h"
#include "shaders/compiled/fullscreen_vert.spv.h"
#include "shaders/compiled/phosphor_frag.dxil.h"
#include "shaders/compiled/phosphor_frag.spv.h"

namespace
{
   // Uniforms : the cbuffer Params of each shader, float4 only (same layout in HLSL and SPIR-V)
   struct PhosphorParams
   {
      float source_size[4];
      float phosphor[4];
      float tint[4];
   };

   struct CrtParams
   {
      float source_size[4];
      float geometry[4];
      float beam[4];
      float mask[4];
      float convergence[4];
      float output[4];
   };

   // One frame of the CPC (50 Hz) : the time the phosphor has to fade between two frames
   const float kFrameMs = 20.0f;
   // Colour of the green phosphor of the GT65, linear light (a choice of look : no measure)
   const float kGreenPhosphor[3] = { 0.06f, 1.0f, 0.10f };

   SDL_GPUShader* CreateShader(SDL_GPUDevice* device, SDL_GPUShaderStage stage, const unsigned char* spirv, size_t spirv_size,
      const unsigned char* dxil, size_t dxil_size, Uint32 samplers, Uint32 uniform_buffers)
   {
      SDL_GPUShaderCreateInfo info = {};
      info.entrypoint = "main";
      info.stage = stage;
      info.num_samplers = samplers;
      info.num_uniform_buffers = uniform_buffers;
      const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
      if (formats & SDL_GPU_SHADERFORMAT_SPIRV)
      {
         info.format = SDL_GPU_SHADERFORMAT_SPIRV;
         info.code = spirv;
         info.code_size = spirv_size;
      }
      else if (formats & SDL_GPU_SHADERFORMAT_DXIL)
      {
         info.format = SDL_GPU_SHADERFORMAT_DXIL;
         info.code = dxil;
         info.code_size = dxil_size;
      }
      else
      {
         return nullptr;
      }
      return SDL_CreateGPUShader(device, &info);
   }

   SDL_GPUGraphicsPipeline* CreatePipeline(SDL_GPUDevice* device, SDL_GPUShader* vertex, SDL_GPUShader* fragment,
      SDL_GPUTextureFormat format)
   {
      SDL_GPUColorTargetDescription target = {};
      target.format = format;
      SDL_GPUGraphicsPipelineCreateInfo info = {};
      info.vertex_shader = vertex;
      info.fragment_shader = fragment;
      info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
      info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
      info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
      info.target_info.color_target_descriptions = &target;
      info.target_info.num_color_targets = 1;
      return SDL_CreateGPUGraphicsPipeline(device, &info);
   }

   void Set(float (&v)[4], float x, float y, float z, float w)
   {
      v[0] = x; v[1] = y; v[2] = z; v[3] = w;
   }
}

bool CrtRenderer::Init(SDL_GPUDevice* device, SDL_GPUTextureFormat target_format, int width, int height)
{
   device_ = device;
   width_ = width;
   height_ = height;

   SDL_GPUShader* vertex = CreateShader(device, SDL_GPU_SHADERSTAGE_VERTEX, fullscreen_vert_spv, sizeof(fullscreen_vert_spv),
      fullscreen_vert_dxil, sizeof(fullscreen_vert_dxil), 0, 0);
   SDL_GPUShader* phosphor = CreateShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, phosphor_frag_spv, sizeof(phosphor_frag_spv),
      phosphor_frag_dxil, sizeof(phosphor_frag_dxil), 2, 1);
   SDL_GPUShader* crt = CreateShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, crt_frag_spv, sizeof(crt_frag_spv),
      crt_frag_dxil, sizeof(crt_frag_dxil), 1, 1);
   if (vertex != nullptr && phosphor != nullptr && crt != nullptr)
   {
      phosphor_pipeline_ = CreatePipeline(device, vertex, phosphor, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT);
      if (phosphor_pipeline_ != nullptr) crt_pipeline_ = CreatePipeline(device, vertex, crt, target_format);
   }
   if (vertex != nullptr) SDL_ReleaseGPUShader(device, vertex);
   if (phosphor != nullptr) SDL_ReleaseGPUShader(device, phosphor);
   if (crt != nullptr) SDL_ReleaseGPUShader(device, crt);

   SDL_GPUTextureCreateInfo texture_info = {};
   texture_info.type = SDL_GPU_TEXTURETYPE_2D;
   texture_info.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
   texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
   texture_info.width = width;
   texture_info.height = height;
   texture_info.layer_count_or_depth = 1;
   texture_info.num_levels = 1;
   for (auto& texture : history_) texture = SDL_CreateGPUTexture(device, &texture_info);

   SDL_GPUSamplerCreateInfo sampler_info = {};
   sampler_info.min_filter = sampler_info.mag_filter = SDL_GPU_FILTER_NEAREST;
   sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
   sampler_info.address_mode_u = sampler_info.address_mode_v = sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
   nearest_ = SDL_CreateGPUSampler(device, &sampler_info);
   sampler_info.min_filter = sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
   linear_ = SDL_CreateGPUSampler(device, &sampler_info);

   if (crt_pipeline_ == nullptr || history_[0] == nullptr || history_[1] == nullptr || nearest_ == nullptr || linear_ == nullptr)
   {
      SDL_Log("Display shaders not available (%s) : the picture is copied without effect", SDL_GetError());
      Shutdown();
      return false;
   }
   history_valid_ = false;
   return true;
}

void CrtRenderer::Shutdown()
{
   if (device_ == nullptr) return;
   if (phosphor_pipeline_ != nullptr) SDL_ReleaseGPUGraphicsPipeline(device_, phosphor_pipeline_);
   if (crt_pipeline_ != nullptr) SDL_ReleaseGPUGraphicsPipeline(device_, crt_pipeline_);
   for (auto& texture : history_)
   {
      if (texture != nullptr) SDL_ReleaseGPUTexture(device_, texture);
      texture = nullptr;
   }
   if (nearest_ != nullptr) SDL_ReleaseGPUSampler(device_, nearest_);
   if (linear_ != nullptr) SDL_ReleaseGPUSampler(device_, linear_);
   phosphor_pipeline_ = crt_pipeline_ = nullptr;
   nearest_ = linear_ = nullptr;
   device_ = nullptr;
}

void CrtRenderer::Phosphor(SDL_GPUCommandBuffer* command_buffer, SDL_GPUTexture* source, const ShaderSettings& settings)
{
   if (!IsReady()) return;
   const int next = 1 - current_;

   PhosphorParams params = {};
   Set(params.source_size, static_cast<float>(width_), static_cast<float>(height_), 1.0f / width_, 1.0f / height_);
   const float k = (settings.persistence > 0.0f) ? std::exp(-kFrameMs / settings.persistence) : 0.0f;
   Set(params.phosphor, k, settings.spot_width, settings.crt_gamma, settings.monochrome ? 1.0f : 0.0f);
   Set(params.tint, kGreenPhosphor[0], kGreenPhosphor[1], kGreenPhosphor[2], history_valid_ ? 1.0f : 0.0f);

   SDL_GPUColorTargetInfo target = {};
   target.texture = history_[next];
   target.load_op = SDL_GPU_LOADOP_DONT_CARE;
   target.store_op = SDL_GPU_STOREOP_STORE;
   SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(command_buffer, &target, 1, nullptr);
   SDL_BindGPUGraphicsPipeline(pass, phosphor_pipeline_);
   SDL_GPUTextureSamplerBinding bindings[2] = { { source, nearest_ }, { history_[current_], nearest_ } };
   SDL_BindGPUFragmentSamplers(pass, 0, bindings, 2);
   SDL_PushGPUFragmentUniformData(command_buffer, 0, &params, sizeof(params));
   SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
   SDL_EndGPURenderPass(pass);

   current_ = next;
   history_valid_ = true;
}

void CrtRenderer::Draw(SDL_GPUCommandBuffer* command_buffer, SDL_GPURenderPass* render_pass, float x, float y, float w, float h,
   const ShaderSettings& settings, bool smooth)
{
   if (!IsReady() || !history_valid_ || w <= 0.0f || h <= 0.0f) return;

   CrtParams params = {};
   Set(params.source_size, static_cast<float>(width_), static_cast<float>(height_), 1.0f / width_, 1.0f / height_);
   const bool spot = settings.beam == ShaderSettings::BEAM_SPOT;
   Set(params.geometry, settings.curvature / 100.0f, settings.corner / 100.0f, settings.vignetting / 100.0f, spot ? 1.0f : 0.0f);
   Set(params.beam, SDL_max(settings.spot_dark, 0.05f), SDL_max(settings.spot_bright, 0.05f), settings.scanline_brightness / 100.0f,
      settings.brightness / 100.0f);
   Set(params.mask, static_cast<float>(settings.mask), settings.mask_strength / 100.0f, settings.mask_pitch, SDL_max(settings.display_gamma, 0.1f));
   Set(params.convergence, settings.red_x, settings.red_y, settings.blue_x, settings.blue_y);
   Set(params.output, w, h, 0.0f, 0.0f);

   SDL_GPUViewport viewport = { x, y, w, h, 0.0f, 1.0f };
   SDL_SetGPUViewport(render_pass, &viewport);
   SDL_Rect scissor = { static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h) };
   SDL_SetGPUScissor(render_pass, &scissor);
   SDL_BindGPUGraphicsPipeline(render_pass, crt_pipeline_);
   // Along the line : the spot interpolates, the pixel lines follow the Filter setting
   SDL_GPUTextureSamplerBinding binding = { history_[current_], (spot || smooth) ? linear_ : nearest_ };
   SDL_BindGPUFragmentSamplers(render_pass, 0, &binding, 1);
   SDL_PushGPUFragmentUniformData(command_buffer, 0, &params, sizeof(params));
   SDL_DrawGPUPrimitives(render_pass, 3, 1, 0, 0);
}

bool CrtRenderer::ToSource(const ShaderSettings& settings, float u, float v, float& source_u, float& source_v)
{
   // ToSource of crt.frag.hlsl
   float cx = u * 2.0f - 1.0f;
   float cy = v * 2.0f - 1.0f;
   const float k = settings.curvature / 100.0f;
   const float x = cx * (1.0f + k * cy * cy);
   const float y = cy * (1.0f + k * cx * cx);
   source_u = x * 0.5f + 0.5f;
   source_v = y * 0.5f + 0.5f;
   return source_u >= 0.0f && source_u < 1.0f && source_v >= 0.0f && source_v < 1.0f;
}
