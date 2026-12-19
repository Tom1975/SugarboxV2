#include "SDLDisplay.h"

#include <chrono>
#include <cstring>

#include "ImageWriter.h"

SDLDisplay::SDLDisplay()
{
   for (auto& frame : frames_)
   {
      frame.assign(kBufferWidth * kBufferHeight, 0xFF000000);
   }
}

SDLDisplay::~SDLDisplay()
{
   Shutdown();
}

bool SDLDisplay::Init(SDL_Window* window)
{
   window_ = window;
   frame_event_type_ = SDL_RegisterEvents(1);

   // The display shaders exist in SPIR-V and DXIL (CrtRenderer) ; with Metal the picture is copied with a blit
   device_ = nullptr;
#ifdef __APPLE__
   // macOS : Vulkan (MoltenVK) first, to have the SPIR-V shaders ; without it, Metal and the blit.
   // A driver chosen by the user (SDL_GPU_DRIVER) is kept.
   if (SDL_GetHint(SDL_HINT_GPU_DRIVER) == nullptr)
   {
      device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan");
   }
#endif
   if (device_ == nullptr)
   {
      device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_MSL, false, nullptr);
   }
   if (device_ == nullptr)
   {
      SDL_Log("SDL_CreateGPUDevice failed : %s", SDL_GetError());
      return false;
   }
   SDL_Log("GPU driver : %s", SDL_GetGPUDeviceDriver(device_));

   if (!SDL_ClaimWindowForGPUDevice(device_, window_))
   {
      SDL_Log("SDL_ClaimWindowForGPUDevice failed : %s", SDL_GetError());
      return false;
   }

   // VSync present mode : with a variable refresh rate screen, the screen refreshes when the frame
   // comes (within its range), and never tears.
   SDL_SetGPUSwapchainParameters(device_, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_VSYNC);
   // A single frame in flight : the frame is shown as soon as possible after its hand over
   SDL_SetGPUAllowedFramesInFlight(device_, 1);

   SDL_GPUTextureCreateInfo texture_info = {};
   texture_info.type = SDL_GPU_TEXTURETYPE_2D;
   texture_info.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
   texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
   // The visible part of the frame, one row per line
   texture_info.width = kWidth;
   texture_info.height = kHeight;
   texture_info.layer_count_or_depth = 1;
   texture_info.num_levels = 1;
   texture_ = SDL_CreateGPUTexture(device_, &texture_info);

   SDL_GPUTransferBufferCreateInfo transfer_info = {};
   transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
   transfer_info.size = kWidth * kHeight * 4;
   transfer_buffer_ = SDL_CreateGPUTransferBuffer(device_, &transfer_info);

   if (texture_ == nullptr || transfer_buffer_ == nullptr)
   {
      SDL_Log("GPU resources creation failed : %s", SDL_GetError());
      return false;
   }
   crt_.Init(device_, SDL_GetGPUSwapchainTextureFormat(device_, window_), kWidth, kHeight);
   return true;
}

void SDLDisplay::Shutdown()
{
   if (device_ == nullptr) return;

   SDL_WaitForGPUIdle(device_);
   crt_.Shutdown();
   if (transfer_buffer_ != nullptr) SDL_ReleaseGPUTransferBuffer(device_, transfer_buffer_);
   if (texture_ != nullptr) SDL_ReleaseGPUTexture(device_, texture_);
   SDL_ReleaseWindowFromGPUDevice(device_, window_);
   SDL_DestroyGPUDevice(device_);
   transfer_buffer_ = nullptr;
   texture_ = nullptr;
   device_ = nullptr;
}

///////////////////////////////////////////////////
// Emulation thread

int* SDLDisplay::GetVideoBuffer(int y)
{
   return &frames_[write_index_][kBufferWidth * y];
}

void SDLDisplay::Reset()
{
   std::fill(frames_[write_index_].begin(), frames_[write_index_].end(), 0xFF000000);
}

void SDLDisplay::SyncOnFrame(bool set)
{
   std::lock_guard<std::mutex> lock(mutex_);
   sync_on_frame_ = set;
   frame_taken_.notify_all();
}

void SDLDisplay::VSync(bool dbg)
{
   {
      std::unique_lock<std::mutex> lock(mutex_);
      // Synchronised on the screen refresh : wait until the previous frame is shown. Never for
      // long : a hidden or minimised window must not stop the emulation.
      if (sync_on_frame_ && frame_ready_)
      {
         frame_taken_.wait_for(lock, std::chrono::milliseconds(100), [this]() { return !frame_ready_ || !sync_on_frame_; });
      }
      // The ready frame not shown yet (if any) is replaced by the newer one
      std::swap(write_index_, ready_index_);
      frame_ready_ = true;
   }

   ++emulated_frames_;
   if (frame_callback_) frame_callback_();

   // Wake the main thread up (once, until it handles it)
   if (!event_pending_.exchange(true))
   {
      SDL_Event event = {};
      event.type = frame_event_type_;
      SDL_PushEvent(&event);
   }
}

///////////////////////////////////////////////////
// Any thread

bool SDLDisplay::CaptureFrameRGBA(std::vector<unsigned char>& rgba, int& width, int& height)
{
   width = kWidth;
   height = kHeight * 2;
   rgba.resize(static_cast<size_t>(width) * height * 4);

   // The frame shown is never the one the emulation draws in : it can be read, under the lock
   // that keeps the main thread from swapping it
   std::lock_guard<std::mutex> lock(mutex_);
   const int* source = frames_[read_index_].data();
   unsigned char* dest = rgba.data();
   for (int y = 0; y < kHeight; y++)
   {
      const int* line = source + (kOriginY + y) * kBufferWidth + kOriginX;
      unsigned char* first = dest + (y * 2) * kWidth * 4;
      for (int x = 0; x < kWidth; x++)
      {
         // 0xAARRGGBB -> R, G, B, A
         const unsigned int pixel = static_cast<unsigned int>(line[x]);
         first[x * 4 + 0] = static_cast<unsigned char>(pixel >> 16);
         first[x * 4 + 1] = static_cast<unsigned char>(pixel >> 8);
         first[x * 4 + 2] = static_cast<unsigned char>(pixel);
         first[x * 4 + 3] = 0xFF;
      }
      // Each line shown twice
      memcpy(first + kWidth * 4, first, kWidth * 4);
   }
   return true;
}

void SDLDisplay::Screenshot(const char* scr_path)
{
   std::vector<unsigned char> rgba;
   int width = 0, height = 0;
   if (!CaptureFrameRGBA(rgba, width, height) || !ImageWriter::SavePng(scr_path, rgba.data(), width, height))
   {
      SDL_Log("Screenshot failed : %s", scr_path);
   }
}

///////////////////////////////////////////////////
// Main thread

bool SDLDisplay::TakeFrame()
{
   event_pending_ = false;
   std::lock_guard<std::mutex> lock(mutex_);
   if (!frame_ready_) return false;
   std::swap(read_index_, ready_index_);
   frame_ready_ = false;
   frame_taken_.notify_all();
   return true;
}

void SDLDisplay::Render(IDisplayOverlay* overlay)
{
   // Taken even without display : the screen captures read the last frame taken
   const bool new_frame = TakeFrame();
   if (device_ == nullptr) return;
   if (new_frame) ++presented_frames_;

   SDL_GPUCommandBuffer* command_buffer = SDL_AcquireGPUCommandBuffer(device_);
   if (command_buffer == nullptr) return;

   if (new_frame)
   {
      // Visible part of the frame -> texture
      Uint8* dest = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(device_, transfer_buffer_, true));
      if (dest != nullptr)
      {
         const int* source = frames_[read_index_].data();
         for (int y = 0; y < kHeight; y++)
         {
            memcpy(dest + y * kWidth * 4, source + (kOriginY + y) * kBufferWidth + kOriginX, kWidth * 4);
         }
         SDL_UnmapGPUTransferBuffer(device_, transfer_buffer_);

         SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(command_buffer);
         SDL_GPUTextureTransferInfo transfer = {};
         transfer.transfer_buffer = transfer_buffer_;
         transfer.pixels_per_row = kWidth;
         transfer.rows_per_layer = kHeight;
         SDL_GPUTextureRegion region = {};
         region.texture = texture_;
         region.w = kWidth;
         region.h = kHeight;
         region.d = 1;
         SDL_UploadToGPUTexture(copy_pass, &transfer, &region, true);
         SDL_EndGPUCopyPass(copy_pass);
         texture_has_frame_ = true;
         // The light of the tube for this frame (persistence : once per emulated frame)
         crt_.Phosphor(command_buffer, texture_, shader_);
      }
   }

   SDL_GPUTexture* swapchain = nullptr;
   Uint32 swapchain_width = 0, swapchain_height = 0;
   if (SDL_WaitAndAcquireGPUSwapchainTexture(command_buffer, window_, &swapchain, &swapchain_width, &swapchain_height)
      && swapchain != nullptr)
   {
      // Black borders
      SDL_GPUColorTargetInfo target = {};
      target.texture = swapchain;
      target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
      target.load_op = SDL_GPU_LOADOP_CLEAR;
      target.store_op = SDL_GPU_STOREOP_STORE;
      SDL_GPURenderPass* render_pass = SDL_BeginGPURenderPass(command_buffer, &target, 1, nullptr);

      // Between the margins (menu and status bars)
      const int area_height = static_cast<int>(swapchain_height) - margin_top_ - margin_bottom_;
      if (texture_has_frame_ && area_height > 0)
      {
         // Fit : the largest 768 x 544 rectangle (the shape of the Qt display) that fits, centred.
         // Integer : the same, at a whole scale (sharp pixels), if the area is big enough.
         // Stretch : the whole area.
         float scale_x = SDL_min(swapchain_width / static_cast<float>(kWidth), area_height / static_cast<float>(kHeight * 2));
         float scale_y = scale_x;
         if (scaling_ == SCALE_INTEGER && scale_x >= 1.0f)
         {
            scale_x = scale_y = SDL_floorf(scale_x);
         }
         else if (scaling_ == SCALE_STRETCH)
         {
            scale_x = swapchain_width / static_cast<float>(kWidth);
            scale_y = area_height / static_cast<float>(kHeight * 2);
         }
         const Uint32 width = static_cast<Uint32>(kWidth * scale_x);
         const Uint32 height = static_cast<Uint32>(kHeight * 2 * scale_y);
         const Uint32 x = (swapchain_width - width) / 2;
         const Uint32 y = margin_top_ + (area_height - static_cast<int>(height)) / 2;
         shown_x_ = static_cast<float>(x);
         shown_y_ = static_cast<float>(y);
         shown_w_ = static_cast<float>(width);
         shown_h_ = static_cast<float>(height);
         swapchain_width_ = static_cast<float>(swapchain_width);

         if (crt_.IsReady())
         {
            crt_.Draw(command_buffer, render_pass, shown_x_, shown_y_, shown_w_, shown_h_, shader_, smooth_);
            SDL_EndGPURenderPass(render_pass);
            render_pass = nullptr;
         }
         else
         {
            // No shader for this backend : the picture copied, each line twice by the scaling
            SDL_EndGPURenderPass(render_pass);
            render_pass = nullptr;
            SDL_GPUBlitInfo blit = {};
            blit.source.texture = texture_;
            blit.source.w = kWidth;
            blit.source.h = kHeight;
            blit.destination.texture = swapchain;
            blit.destination.x = x;
            blit.destination.y = y;
            blit.destination.w = width;
            blit.destination.h = height;
            blit.load_op = SDL_GPU_LOADOP_LOAD;
            blit.filter = smooth_ ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(command_buffer, &blit);
         }
      }
      if (render_pass != nullptr) SDL_EndGPURenderPass(render_pass);

      if (overlay != nullptr)
      {
         overlay->Prepare(command_buffer);
         target.load_op = SDL_GPU_LOADOP_LOAD;
         render_pass = SDL_BeginGPURenderPass(command_buffer, &target, 1, nullptr);
         overlay->Draw(command_buffer, render_pass);
         SDL_EndGPURenderPass(render_pass);
      }
   }
   SDL_SubmitGPUCommandBuffer(command_buffer);
}

bool SDLDisplay::CaptureShownRGBA(std::vector<unsigned char>& rgba, int& width, int& height)
{
   if (device_ == nullptr || !crt_.IsReady() || !texture_has_frame_) return false;
   const SDL_GPUTextureFormat format = SDL_GetGPUSwapchainTextureFormat(device_, window_);
   const bool bgra = format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
   if (!bgra && format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM) return false;
   // The size shown, or twice the picture if nothing was shown yet
   width = (shown_w_ >= 1.0f) ? static_cast<int>(shown_w_) : kWidth * 2;
   height = (shown_h_ >= 1.0f) ? static_cast<int>(shown_h_) : kHeight * 4;

   SDL_GPUTextureCreateInfo texture_info = {};
   texture_info.type = SDL_GPU_TEXTURETYPE_2D;
   texture_info.format = format;
   texture_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
   texture_info.width = width;
   texture_info.height = height;
   texture_info.layer_count_or_depth = 1;
   texture_info.num_levels = 1;
   SDL_GPUTexture* texture = SDL_CreateGPUTexture(device_, &texture_info);
   SDL_GPUTransferBufferCreateInfo transfer_info = {};
   transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
   transfer_info.size = static_cast<Uint32>(width * height * 4);
   SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device_, &transfer_info);
   SDL_GPUCommandBuffer* command_buffer = (texture != nullptr && transfer != nullptr) ? SDL_AcquireGPUCommandBuffer(device_) : nullptr;
   bool done = false;
   if (command_buffer != nullptr)
   {
      SDL_GPUColorTargetInfo target = {};
      target.texture = texture;
      target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
      target.load_op = SDL_GPU_LOADOP_CLEAR;
      target.store_op = SDL_GPU_STOREOP_STORE;
      SDL_GPURenderPass* render_pass = SDL_BeginGPURenderPass(command_buffer, &target, 1, nullptr);
      crt_.Draw(command_buffer, render_pass, 0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), shader_, smooth_);
      SDL_EndGPURenderPass(render_pass);

      SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(command_buffer);
      SDL_GPUTextureRegion region = {};
      region.texture = texture;
      region.w = width;
      region.h = height;
      region.d = 1;
      SDL_GPUTextureTransferInfo destination = {};
      destination.transfer_buffer = transfer;
      destination.pixels_per_row = width;
      destination.rows_per_layer = height;
      SDL_DownloadFromGPUTexture(copy_pass, &region, &destination);
      SDL_EndGPUCopyPass(copy_pass);

      SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command_buffer);
      if (fence != nullptr)
      {
         SDL_WaitForGPUFences(device_, true, &fence, 1);
         SDL_ReleaseGPUFence(device_, fence);
         const Uint8* pixels = static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(device_, transfer, false));
         if (pixels != nullptr)
         {
            rgba.assign(pixels, pixels + static_cast<size_t>(width) * height * 4);
            SDL_UnmapGPUTransferBuffer(device_, transfer);
            for (size_t i = 0; i < rgba.size(); i += 4)
            {
               if (bgra) std::swap(rgba[i], rgba[i + 2]);
               rgba[i + 3] = 0xFF;
            }
            done = true;
         }
      }
   }
   if (transfer != nullptr) SDL_ReleaseGPUTransferBuffer(device_, transfer);
   if (texture != nullptr) SDL_ReleaseGPUTexture(device_, texture);
   return done;
}

bool SDLDisplay::WindowToMonitor(float window_x, float window_y, int& x, int& y) const
{
   if (window_ == nullptr || shown_w_ <= 0.0f || shown_h_ <= 0.0f) return false;
   int window_width = 0, window_height = 0;
   SDL_GetWindowSize(window_, &window_width, &window_height);
   if (window_width <= 0) return false;
   // Window coordinates -> swapchain pixels (high DPI)
   const float density = swapchain_width_ / static_cast<float>(window_width);
   const float u = (window_x * density - shown_x_) / shown_w_;
   const float v = (window_y * density - shown_y_) / shown_h_;
   if (u < 0.0f || u >= 1.0f || v < 0.0f || v >= 1.0f) return false;
   // Where the shaders take this point of the picture from (curved tube), when they draw it
   float source_u = u, source_v = v;
   if (crt_.IsReady() && !CrtRenderer::ToSource(shader_, u, v, source_u, source_v)) return false;
   // The picture is the part kOriginX, kOriginY, kWidth x kHeight of the monitor lines
   x = kOriginX + static_cast<int>(source_u * kWidth);
   y = kOriginY + static_cast<int>(source_v * kHeight);
   return true;
}
