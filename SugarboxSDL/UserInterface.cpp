#include "UserInterface.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlgpu3.h"

#include "Emulation.h"
#include "ImageWriter.h"
#include "SDLSound.h"
#include "Translate.h"
#include "UiStyle.h"

namespace
{
   const SDL_DialogFileFilter kAllFiles = { "All files", "*" };

   const SDL_DialogFileFilter kScriptFilters[] = { { "CSL script", "csl" }, kAllFiles };
   const SDL_DialogFileFilter kTapeLoadFilters[] = { { "Tape dump", "wav;cdt;csw;tzx" }, kAllFiles };
   const SDL_DialogFileFilter kSnaFilters[] = { { "Snapshot", "sna" }, kAllFiles };
   const SDL_DialogFileFilter kSnrFilters[] = { { "Snapshot record", "snr" }, kAllFiles };
   const SDL_DialogFileFilter kCprFilters[] = { { "Cartridge", "cpr;bin;xpr" }, kAllFiles };
   const SDL_DialogFileFilter kPngFilters[] = { { "PNG image", "png" } };

   // Same order as the filters
   const SDL_DialogFileFilter kTapeSaveFilters[] = {
      { "WAV", "wav" }, { "CDT-drb", "cdt" }, { "CDT-CSW", "cdt" }, { "CSW 1.1", "csw" }, { "CSW 2.0", "csw" } };
   const Emulation::TapeFormat kTapeSaveFormats[] = {
      Emulation::TAPE_WAV, Emulation::TAPE_CDT_DRB, Emulation::TAPE_CDT_CSW, Emulation::TAPE_CSW11, Emulation::TAPE_CSW20 };
   const int kNbTapeSaveFormats = 5;

   const char* kMenuHelp = "A : choose.   B : back.   Right stick and R2 : pointer.";

   // Speeds of the menu
   enum { SPEED_CUSTOM, SPEED_VSYNC, SPEED_SOUND, SPEED_GSYNC, SPEED_FULL };

   std::string LowerExtension(const std::string& path)
   {
      std::string extension = std::filesystem::u8path(path).extension().u8string();
      if (!extension.empty() && extension[0] == '.') extension.erase(0, 1);
      for (auto& c : extension) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
      return extension;
   }

   // First extension of a "a;b;c" pattern
   std::string FirstExtension(const char* pattern)
   {
      std::string extension = pattern;
      const size_t separator = extension.find(';');
      if (separator != std::string::npos) extension.erase(separator);
      return extension;
   }
}

bool UserInterface::Init(SDL_Window* window, SDLDisplay* display, Emulation* emulation, SDLSound* sound, IUserInterfaceHost* host, float scale,
   const char* layout_file, bool single_window)
{
   SDL_GPUDevice* device = display->GetDevice();
   window_ = window;
   display_ = display;
   emulation_ = emulation;
   sound_ = sound;
   host_ = host;
   single_window_ = single_window;

   IMGUI_CHECKVERSION();
   ImGui::CreateContext();
   ImGuiIO& io = ImGui::GetIO();
   // No keyboard navigation : the keyboard is the one of the emulated machine, unless a text is edited.
   // Windows can leave the main one : they become system windows (multi-viewports), so the
   // debugger can sit beside the emulated screen.
   io.IniFilename = layout_file;
   io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
   if (!single_window) io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
   io.ConfigDpiScaleFonts = true;
   io.ConfigDpiScaleViewports = true;
   // Font, colours (system windows look like the others)
   UiStyle::Apply(scale);

   if (!ImGui_ImplSDL3_InitForSDLGPU(window))
   {
      return false;
   }
   // The gamepads are read by GamepadNavigation
   ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);
   ImGui_ImplSDLGPU3_InitInfo init_info = {};
   init_info.Device = device;
   init_info.ColorTargetFormat = SDL_GetGPUSwapchainTextureFormat(device, window);
   init_info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
   // Windows of their own : presented without waiting (the backend skips a window not ready)
   init_info.SwapchainComposition = SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
   init_info.PresentMode = SDL_GPU_PRESENTMODE_VSYNC;
   if (!ImGui_ImplSDLGPU3_Init(&init_info))
   {
      return false;
   }
   initialised_ = true;

   dialogs_.Init(window);
   settings_dialog_.Init(&dialogs_, host);
   debugger_.Init(emulation);
   peripherals_.Init(&dialogs_, emulation);

   // Disk formats. The strings are all stored before the filters point to them.
   const std::vector<FormatType*> load_formats = disk_builder_.GetFormatsList(DiskBuilder::READ);
   disk_save_formats_ = disk_builder_.GetFormatsList(DiskBuilder::WRITE);

   std::string disk_pattern;
   for (const auto& format : load_formats)
   {
      if (!disk_pattern.empty()) disk_pattern += ";";
      disk_pattern += format->GetFormatExt();
   }
   media_pattern_ = disk_pattern + ";sna;snr;wav;cdt;csw;tzx;cpr;xpr;bin;zip;csl";

   filter_strings_.reserve(1 + disk_save_formats_.size() * 2);
   filter_strings_.push_back(disk_pattern);
   for (const auto& format : disk_save_formats_)
   {
      filter_strings_.push_back(format->GetFormatDescriptor());
      filter_strings_.push_back(format->GetFormatExt());
   }
   disk_load_filters_ = { { "Disk dump", filter_strings_[0].c_str() }, kAllFiles };
   for (size_t i = 0; i < disk_save_formats_.size(); i++)
   {
      disk_save_filters_.push_back({ filter_strings_[1 + i * 2].c_str(), filter_strings_[2 + i * 2].c_str() });
   }
   media_filters_ = { { "Media", media_pattern_.c_str() }, kAllFiles };
   media_browser_.Init(&disk_builder_, media_pattern_);
   cpc_keyboard_.Init(emulation);
   return true;
}

void UserInterface::Shutdown()
{
   if (!initialised_) return;
   initialised_ = false;
   ImGui_ImplSDL3_Shutdown();
   ImGui_ImplSDLGPU3_Shutdown();
   ImGui::DestroyContext();
}

void UserInterface::ProcessEvent(const SDL_Event& event)
{
   if (initialised_) ImGui_ImplSDL3_ProcessEvent(&event);
   navigation_.ProcessEvent(event);
   switch (event.type)
   {
   case SDL_EVENT_DROP_BEGIN:
   case SDL_EVENT_DROP_POSITION:
      dragging_ = true;
      drag_position_ = ImVec2(event.drop.x, event.drop.y);
      break;
   case SDL_EVENT_DROP_FILE:
   case SDL_EVENT_DROP_COMPLETE:
      dragging_ = false;
      break;
   default:
      break;
   }
}

int UserInterface::DriveAt(float x, float y) const
{
   if (!initialised_ || !host_->GetSettings().show_toolbar) return -1;
   for (int drive = 0; drive < 2; drive++)
   {
      if (x >= drive_button_min_[drive].x && x < drive_button_max_[drive].x && y >= drive_button_min_[drive].y && y < drive_button_max_[drive].y)
      {
         return drive;
      }
   }
   return -1;
}

void UserInterface::AddRecent(const std::string& path)
{
   host_->GetSettings().AddRecentMedia(path);
   SetCurrentMedia(path);
}

void UserInterface::HandleBrowserAction(const MediaBrowser::Action& action)
{
   if (action.kind == MediaBrowser::Action::NONE) return;
   // Chosen with the gamepad : back to the game, a new one unless a disk is only inserted
   const bool restart = gamepad_ui_;
   if (gamepad_ui_) LeaveGamepadMenu();
   switch (action.kind)
   {
   case MediaBrowser::Action::OPEN:
      host_->LoadMedia(action.path, 0, restart);
      break;
   case MediaBrowser::Action::INSERT_DISK:
      BeforeDiskChange(action.drive, [this, action]() {
         if (emulation_->LoadDisk(action.path.c_str(), action.drive) == 0) AddRecent(action.path);
      });
      break;
   case MediaBrowser::Action::RUN_FILE:
      BeforeDiskChange(0, [this, action, restart]() {
         if (restart) emulation_->HardReset();
         // The RUN is typed when the disk is in the drive
         emulation_->SetNextRun(action.file);
         if (emulation_->LoadDisk(action.path.c_str(), 0) == 0) AddRecent(action.path);
         else emulation_->SetNextRun(std::string());
      });
      break;
   default:
      break;
   }
}

void UserInterface::RenderPlatformWindows()
{
   if (!initialised_ || (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) == 0) return;
   ImGui::UpdatePlatformWindows();
   ImGui::RenderPlatformWindowsDefault();
}

void UserInterface::DrawLightPenPointer()
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   if (board->PluggedLightSensors().empty() || SDL_GetMouseFocus() != window_ || ImGui::GetIO().WantCaptureMouse) return;

   float window_x = 0.0f, window_y = 0.0f;
   SDL_GetMouseState(&window_x, &window_y);
   int x = 0, y = 0;
   if (!display_->WindowToMonitor(window_x, window_y, x, y)) return;

   ImGui::SetMouseCursor(ImGuiMouseCursor_None);
   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   const ImVec2 at(viewport->Pos.x + window_x, viewport->Pos.y + window_y);
   ImDrawList* draw = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
   const float size = ImGui::GetFontSize();
   // The left button : the pen pressed, or the trigger pulled
   const bool pressed = (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
   const ImU32 dark = IM_COL32(0, 0, 0, 200);
   const ImU32 light = pressed ? IM_COL32(255, 80, 60, 255) : IM_COL32(255, 255, 255, 230);
   // Black under white : seen on any colour of the CPC screen
   for (int pass = 0; pass < 2; pass++)
   {
      const ImU32 colour = pass == 0 ? dark : light;
      const float thickness = pass == 0 ? 3.0f : 1.0f;
      draw->AddLine(ImVec2(at.x - size, at.y), ImVec2(at.x - size * 0.3f, at.y), colour, thickness);
      draw->AddLine(ImVec2(at.x + size * 0.3f, at.y), ImVec2(at.x + size, at.y), colour, thickness);
      draw->AddLine(ImVec2(at.x, at.y - size), ImVec2(at.x, at.y - size * 0.3f), colour, thickness);
      draw->AddLine(ImVec2(at.x, at.y + size * 0.3f), ImVec2(at.x, at.y + size), colour, thickness);
      draw->AddCircle(at, size * 0.3f, colour, 0, thickness);
   }
   if (pressed) draw->AddCircleFilled(at, size * 0.15f, light);
}

bool UserInterface::WantsMouse() const
{
   return initialised_ && ImGui::GetIO().WantCaptureMouse;
}

bool UserInterface::WantsKeyboard() const
{
   return initialised_ && (ImGui::GetIO().WantCaptureKeyboard || debugger_.HasFocus() || peripherals_.HasFocus() || settings_dialog_.HasFocus());
}

///////////////////////////////////////////////////
// Rendering

void UserInterface::Prepare(SDL_GPUCommandBuffer* command_buffer)
{
   ImGui_ImplSDLGPU3_PrepareDrawData(ImGui::GetDrawData(), command_buffer);
}

void UserInterface::Draw(SDL_GPUCommandBuffer* command_buffer, SDL_GPURenderPass* render_pass)
{
   ImGui_ImplSDLGPU3_RenderDrawData(ImGui::GetDrawData(), command_buffer, render_pass);
}

void UserInterface::BuildFrame(const Statistics& statistics)
{
   ImGui_ImplSDLGPU3_NewFrame();
   ImGui_ImplSDL3_NewFrame();
   ImGuiIO& io = ImGui::GetIO();
   // The gamepads belong to the CPC, but while the interface asks for them
   if (UsesGamepad()) io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
   else io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
   navigation_.NewFrame(UsesGamepad());
   // The windows of the system are out of reach of a gamepad
   dialogs_.SetInWindow(single_window_ || gamepad_ui_);
   dialogs_.SetFolder(host_->GetSettings().browser_folder);
   // Read from a sofa, or on the small screen of a handheld : the texts follow the height of the screen
   if (single_window_)
   {
      int width = 0, height = 0;
      SDL_GetWindowSize(window_, &width, &height);
      ImGui::GetStyle().FontScaleMain = SDL_clamp(height / 600.0f, 1.0f, 4.0f);
   }
   ImGui::NewFrame();

   // In full screen, the bars are shown over the emulated screen, and only when the mouse is
   // at the top of the screen (or while a menu is open)
   const bool full_screen = host_->IsFullScreen();
   // Mouse position : in screen coordinates (multi-viewports)
   const float mouse_y = io.MousePos.y - ImGui::GetMainViewport()->Pos.y;
   const bool mouse_at_top = io.MousePos.y > -FLT_MAX && mouse_y >= 0.0f && mouse_y < ImGui::GetFrameHeight() * 3.0f;
   const bool show_bars = !full_screen || (popup_open_ && !UsesGamepad()) || mouse_at_top;

   top_margin_ = 0;
   bottom_margin_ = 0;
   if (show_bars)
   {
      DrawMenuBar();
      if (host_->GetSettings().show_toolbar) DrawToolbar();
      if (host_->GetSettings().show_status_bar) DrawStatusBar(statistics);
      if (full_screen)
      {
         top_margin_ = 0;
         bottom_margin_ = 0;
      }
   }
   if (open_debugger_)
   {
      open_debugger_ = false;
      debugger_.OpenDebugger();
   }
   DrawLightPenPointer();
   DrawToasts();
   debugger_.Draw();
   peripherals_.Draw(gamepad_ui_);
   settings_dialog_.Draw(gamepad_ui_);
   HandleBrowserAction(media_browser_.Draw(host_->GetSettings(), gamepad_ui_));
   DrawTapeWindow();
   cpc_keyboard_.Draw(gamepad_ui_);
   DrawGamepadMenu();
   dialogs_.Draw();
   navigation_.Draw();
   popup_open_ = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);

   ImGui::Render();
}

bool UserInterface::IsSpeed(int limit, int speed) const
{
   EmulatorEngine* engine = emulation_->GetEngine();
   switch (limit)
   {
   case SPEED_CUSTOM: return engine->GetSpeedLimit() == EmulatorEngine::E_CUSTOM && static_cast<int>(engine->GetSpeed()) == speed;
   case SPEED_VSYNC: return engine->GetSpeedLimit() == EmulatorEngine::E_VBL;
   case SPEED_SOUND: return engine->GetSpeedLimit() == EmulatorEngine::E_SOUND;
   case SPEED_GSYNC: return engine->GetSpeedLimit() == EmulatorEngine::E_SOUND_AND_VBL;
   default: return engine->GetSpeedLimit() == EmulatorEngine::E_FULL;
   }
}

void UserInterface::SetSpeed(int limit, int speed)
{
   const Emulation::CommandLock lock(emulation_);
   EmulatorEngine* engine = emulation_->GetEngine();
   switch (limit)
   {
   case SPEED_CUSTOM:
      engine->SetSpeedLimit(EmulatorEngine::E_CUSTOM);
      engine->SetSpeed(speed);
      break;
   case SPEED_VSYNC:
      engine->SetSpeedLimit(EmulatorEngine::E_VBL);
      engine->SetSpeed(100);
      break;
   case SPEED_SOUND:
      engine->SetSpeedLimit(EmulatorEngine::E_SOUND);
      engine->SetSpeed(100);
      break;
   case SPEED_GSYNC:
      engine->SetSpeedLimit(EmulatorEngine::E_SOUND_AND_VBL);
      engine->SetSpeed(100);
      break;
   default:
      engine->SetSpeedLimit(EmulatorEngine::E_FULL);
      break;
   }
}

void UserInterface::DrawDiskMenu(int drive)
{
   EmulatorEngine* engine = emulation_->GetEngine();
   const bool disk_present = emulation_->IsDiskPresent(drive);

   if (ImGui::MenuItem(Tr("Insert..."))) OpenDialog(DLG_INSERT_DISK, drive);
   if (ImGui::BeginMenu(Tr("Insert blank disk")))
   {
      if (ImGui::MenuItem(Tr("Vendor format"))) BeforeDiskChange(drive, [this, drive]() { emulation_->InsertBlankDisk(drive, IDisk::VENDOR); });
      if (ImGui::MenuItem(Tr("Data format"))) BeforeDiskChange(drive, [this, drive]() { emulation_->InsertBlankDisk(drive, IDisk::DATA); });
      ImGui::EndMenu();
   }
   if (ImGui::MenuItem(Tr("Flip"), nullptr, false, disk_present))
   {
      const Emulation::CommandLock lock(emulation_);
      engine->FlipDisk(drive);
   }
   if (ImGui::MenuItem(Tr("Eject"), nullptr, false, disk_present))
   {
      BeforeDiskChange(drive, [this, engine, drive]() {
         const Emulation::CommandLock lock(emulation_);
         engine->Eject(drive);
      });
   }
   if (ImGui::MenuItem(Tr("Save as..."), nullptr, false, disk_present)) OpenDialog(DLG_SAVE_DISK, drive);
}

void UserInterface::DrawMenuBar()
{
   if (!ImGui::BeginMainMenuBar()) return;
   top_margin_ = static_cast<int>(ImGui::GetWindowSize().y * ImGui::GetIO().DisplayFramebufferScale.y);

   DrawMenus();
   ImGui::EndMainMenuBar();
}

void UserInterface::DrawMenus()
{
   EmulatorEngine* engine = emulation_->GetEngine();

   if (ImGui::BeginMenu(Tr("File")))
   {
      if (ImGui::MenuItem(Tr("Open media..."))) OpenDialog(DLG_OPEN_MEDIA);
      if (ImGui::MenuItem(Tr("Media browser..."))) media_browser_.Open();
      AppSettings& recent = host_->GetSettings();
      if (ImGui::BeginMenu(Tr("Recent media"), !recent.recent_media.empty()))
      {
         std::string chosen;
         for (const auto& path : recent.recent_media)
         {
            if (ImGui::MenuItem(std::filesystem::u8path(path).filename().u8string().c_str())) chosen = path;
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", path.c_str());
         }
         ImGui::Separator();
         if (ImGui::MenuItem(Tr("Clear the list"))) recent.recent_media.clear();
         ImGui::EndMenu();
         // After the loop : loading changes the list
         if (!chosen.empty())
         {
            leave_menu_ = true;
            host_->LoadMedia(chosen, 0, gamepad_ui_);
         }
      }
      if (ImGui::MenuItem(Tr("Run CSL script..."))) OpenDialog(DLG_RUN_SCRIPT);
      ImGui::Separator();
      if (ImGui::MenuItem(Tr("Autoload"), nullptr, emulation_->IsAutoloadEnabled()))
      {
         emulation_->ToggleAutoload();
         host_->GetSettings().autoload = emulation_->IsAutoloadEnabled();
      }
      if (ImGui::MenuItem(Tr("Type the clipboard text"), nullptr, false, SDL_HasClipboardText()))
      {
         char* text = SDL_GetClipboardText();
         if (text != nullptr)
         {
            emulation_->AutoType(text);
            SDL_free(text);
         }
      }
      ImGui::Separator();
      if (ImGui::MenuItem(Tr("Settings..."))) settings_dialog_.Open();
      ImGui::Separator();
      if (ImGui::MenuItem(Tr("Exit"))) host_->Quit();
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu(Tr("Control")))
   {
      if (ImGui::MenuItem(Tr("Power on / off")))
      {
         emulation_->HardReset();
         leave_menu_ = true;
      }
      if (ImGui::MenuItem(Tr("Pause"), nullptr, !emulation_->EmulationRun() && !paused_by_menu_))
      {
         // Already paused by the menu of the gamepad : it becomes the pause of the user
         if (paused_by_menu_) paused_by_menu_ = false;
         else emulation_->Pause();
      }
      if (ImGui::MenuItem(Tr("CPC keyboard..."), nullptr, cpc_keyboard_.IsOpen())) cpc_keyboard_.Open();
      if (ImGui::BeginMenu(Tr("Speed")))
      {
         static const int speeds[] = { 10, 50, 100, 150, 200, 400 };
         for (const int speed : speeds)
         {
            char label[16];
            std::snprintf(label, sizeof(label), "%d %%", speed);
            if (ImGui::MenuItem(label, nullptr, IsSpeed(SPEED_CUSTOM, speed))) SetSpeed(SPEED_CUSTOM, speed);
         }
         ImGui::Separator();
         if (ImGui::MenuItem(Tr("G-Sync / FreeSync (frames paced, sound follows)"), nullptr, IsSpeed(SPEED_GSYNC, 0))) SetSpeed(SPEED_GSYNC, 0);
         if (ImGui::MenuItem(Tr("Sound"), nullptr, IsSpeed(SPEED_SOUND, 0))) SetSpeed(SPEED_SOUND, 0);
         if (ImGui::MenuItem(Tr("Screen refresh (VSync)"), nullptr, IsSpeed(SPEED_VSYNC, 0))) SetSpeed(SPEED_VSYNC, 0);
         if (ImGui::MenuItem(Tr("Maximum"), nullptr, IsSpeed(SPEED_FULL, 0))) SetSpeed(SPEED_FULL, 0);
         ImGui::EndMenu();
      }
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu(Tr("Machine")))
   {
      MachineSettings* current = engine->GetSettings();
      SettingsList* machines = host_->GetMachines();
      for (unsigned int i = 0; i < machines->GetNumberOfConfigurations(); i++)
      {
         MachineSettings* settings = machines->GetConfiguration(i);
         if (settings == nullptr) continue;
         const bool selected = current != nullptr && *current == *settings;
         ImGui::PushID(static_cast<int>(i));
         if (ImGui::MenuItem(settings->GetShortDescription(), nullptr, selected))
         {
            settings->Load();
            emulation_->ChangeConfig(settings);
            leave_menu_ = true;
         }
         ImGui::PopID();
      }
      ImGui::Separator();
      peripherals_.DrawMenu();
      ImGui::EndMenu();
   }

   const bool fdc_present = engine->GetSettings() == nullptr || engine->GetSettings()->FDCPlugged();
   if (ImGui::BeginMenu(Tr("Disk"), fdc_present))
   {
      if (ImGui::BeginMenu(Tr("Drive A")))
      {
         DrawDiskMenu(0);
         ImGui::EndMenu();
      }
      if (ImGui::BeginMenu(Tr("Drive B")))
      {
         DrawDiskMenu(1);
         ImGui::EndMenu();
      }
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu(Tr("Tape")))
   {
      if (ImGui::MenuItem(Tr("Tape recorder..."), nullptr, tape_window_open_)) tape_window_open_ = !tape_window_open_;
      ImGui::Separator();
      if (ImGui::MenuItem(Tr("Insert..."))) OpenDialog(DLG_INSERT_TAPE);
      if (ImGui::MenuItem(Tr("Save as..."))) OpenDialog(DLG_SAVE_TAPE);
      ImGui::Separator();
      if (ImGui::MenuItem(Tr("Play"))) emulation_->TapePlay();
      if (ImGui::MenuItem(Tr("Record"))) emulation_->TapeRecord();
      if (ImGui::MenuItem(Tr("Pause"))) emulation_->TapePause();
      if (ImGui::MenuItem(Tr("Stop"))) emulation_->TapeStop();
      if (ImGui::MenuItem(Tr("Rewind"))) emulation_->TapeRewind();
      if (ImGui::MenuItem(Tr("Fast forward"))) emulation_->TapeFastForward();
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu(Tr("Snapshot")))
   {
      const bool quick_available = engine->IsQuickSnapAvailable();
      if (ImGui::MenuItem(Tr("Load..."))) OpenDialog(DLG_LOAD_SNA);
      if (ImGui::MenuItem(Tr("Save..."))) OpenDialog(DLG_SAVE_SNA);
      if (ImGui::MenuItem(Tr("Quick load"), nullptr, false, quick_available))
      {
         emulation_->QuickLoadsnapshot();
         leave_menu_ = true;
      }
      if (ImGui::MenuItem(Tr("Quick save"), nullptr, false, quick_available)) emulation_->QuickSavesnapshot();
      ImGui::Separator();
      if (ImGui::MenuItem(Tr("Play a record (SNR)..."))) OpenDialog(DLG_LOAD_SNR);
      if (ImGui::MenuItem(Tr("Stop the playback"), nullptr, false, engine->IsSnrReplaying()))
      {
         const Emulation::CommandLock lock(emulation_);
         engine->StopPlayback();
      }
      if (ImGui::MenuItem(Tr("Record (SNR)..."))) OpenDialog(DLG_RECORD_SNR);
      if (ImGui::MenuItem(Tr("Stop the record"), nullptr, false, engine->IsSnrRecording()))
      {
         const Emulation::CommandLock lock(emulation_);
         engine->StopRecord();
      }
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu(Tr("Cartridge")))
   {
      if (ImGui::MenuItem(Tr("Load..."))) OpenDialog(DLG_LOAD_CPR);
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu(Tr("Debug")))
   {
      debugger_.DrawMenu();
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu(Tr("Display")))
   {
      if (ImGui::MenuItem(Tr("Full screen"), "Alt+Enter", host_->IsFullScreen())) host_->ToggleFullScreen();
      AppSettings& bars = host_->GetSettings();
      ImGui::MenuItem(Tr("Toolbar"), nullptr, &bars.show_toolbar);
      ImGui::MenuItem(Tr("Status bar"), nullptr, &bars.show_status_bar);
      ImGui::Separator();
      if (ImGui::MenuItem(Tr("Screenshot"), "F12")) QuickScreenshot();
      if (ImGui::MenuItem(Tr("Screenshot as shown (display effects)"), "Shift+F12")) QuickScreenshot(true);
      if (ImGui::MenuItem(Tr("Save screenshot as..."))) OpenDialog(DLG_SAVE_SCREENSHOT);
      ImGui::EndMenu();
   }

   if (ImGui::BeginMenu(Tr("Sound")))
   {
      // Kept in the preferences, saved at exit
      AppSettings& settings = host_->GetSettings();
      bool muted = sound_->IsMuted();
      if (ImGui::MenuItem(Tr("Mute"), nullptr, muted))
      {
         sound_->Mute(!muted);
         settings.mute = !muted;
      }
      float volume = sound_->GetVolume() * 100.0f;
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
      if (ImGui::SliderFloat(Tr("Volume"), &volume, 0.0f, 100.0f, "%.0f %%"))
      {
         sound_->SetVolume(volume / 100.0f);
         settings.volume = volume / 100.0f;
         settings.mute = sound_->IsMuted();
      }
      ImGui::EndMenu();
   }
}

void UserInterface::DrawDriveStatus(int drive)
{
   EmulatorEngine* engine = emulation_->GetEngine();
   // 0 : no disk; 1 : idle; 2 : read; 3 : write
   const int status = engine->IsDiskRunning(drive);
   static const ImU32 colors[] = {
      IM_COL32(0x70, 0x70, 0x70, 0xFF), IM_COL32(0x90, 0x00, 0x00, 0xFF), IM_COL32(0x00, 0xFF, 0x00, 0xFF), IM_COL32(0xFF, 0x00, 0x00, 0xFF) };

   ImGui::SameLine(0.0f, ImGui::GetFontSize());
   ImGui::BeginGroup();
   ImGui::Text("%c:", 'A' + drive);
   ImGui::SameLine(0.0f, ImGui::GetFontSize() * 0.3f);

   const float size = ImGui::GetFontSize();
   const ImVec2 position = ImGui::GetCursorScreenPos();
   ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(position.x + size * 0.5f, position.y + size * 0.5f), size * 0.35f,
      colors[(status >= 0 && status <= 3) ? status : 0]);
   ImGui::Dummy(ImVec2(size, size));
   if (status != 0)
   {
      ImGui::SameLine(0.0f, ImGui::GetFontSize() * 0.3f);
      ImGui::Text("%02d", engine->GetFDC()->GetCurrentTrack(drive));
   }
   ImGui::EndGroup();
   const std::string popup = "##drivepanel" + std::to_string(drive);
   if (ImGui::IsItemHovered())
   {
      const char* path = engine->GetFDC()->GetDiskPath(drive);
      ImGui::SetTooltip("%s%s%s", (status != 0 && path != nullptr) ? path : "", (status != 0 && path != nullptr && path[0] != 0) ? "\n" : "",
         Tr("Click : the drive"));
   }
   if (ImGui::IsItemClicked()) ImGui::OpenPopup(popup.c_str());
   if (ImGui::BeginPopup(popup.c_str()))
   {
      DrawDrivePanel(drive);
      ImGui::EndPopup();
   }
}

void UserInterface::DrawStatusBar(const Statistics& statistics)
{
   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   const ImGuiStyle& style = ImGui::GetStyle();
   const float height = ImGui::GetFrameHeight();

   ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + viewport->Size.y - height));
   ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, height));
   ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(style.WindowPadding.x, style.FramePadding.y));
   ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.0f, 1.0f));
   ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
   ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
   ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
   const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
      | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus;
   if (ImGui::Begin("##status", nullptr, flags))
   {
      bottom_margin_ = static_cast<int>(height * ImGui::GetIO().DisplayFramebufferScale.y);

      EmulatorEngine* engine = emulation_->GetEngine();
      if (!emulation_->EmulationRun())
      {
         ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "%s", Tr("Paused"));
      }
      else
      {
         ImGui::Text("%u %%", statistics.speed);
      }
      if (ImGui::IsItemHovered())
      {
         ImGui::SetTooltip(Tr("%.1f frames/s emulated, %.1f shown"), statistics.emulated_frames, statistics.shown_frames);
      }

      if (engine->GetSettings() == nullptr || engine->GetSettings()->FDCPlugged())
      {
         DrawDriveStatus(0);
         DrawDriveStatus(1);
      }

      const unsigned int tape_length = engine->GetTape()->LengthOfTape();
      if (tape_length > 0)
      {
         const unsigned int counter = engine->GetTape()->GetCounter();
         ImGui::SameLine(0.0f, ImGui::GetFontSize());
         ImGui::Text("%s %02u:%02u / %02u:%02u", Tr("Tape"), counter / 60, counter % 60, tape_length / 60, tape_length % 60);
         if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Click : the tape recorder"));
         if (ImGui::IsItemClicked()) tape_window_open_ = true;
      }

      peripherals_.DrawStatus();

      if (sound_->IsMuted())
      {
         ImGui::SameLine(0.0f, ImGui::GetFontSize());
         ImGui::TextDisabled("%s", Tr("Muted"));
      }

   }
   ImGui::End();
   ImGui::PopStyleColor();
   ImGui::PopStyleVar(4);
}

///////////////////////////////////////////////////
// Dialogs

void UserInterface::BeforeDiskChange(int drive, std::function<void()> action)
{
   // Without interface (hidden, on a machine without GPU), there is nobody to ask
   if (emulation_ == nullptr || !emulation_->GetEngine()->IsDiskModified(drive))
   {
      action();
      return;
   }
   dialogs_.Ask(drive == 0
      ? Tr("The disk in drive A was modified, and not saved.\nContinue, and lose the changes ?")
      : Tr("The disk in drive B was modified, and not saved.\nContinue, and lose the changes ?"), Tr("Continue"), Tr("Cancel"), std::move(action));
}

void UserInterface::BeforeTapeChange(std::function<void()> action)
{
   if (emulation_ == nullptr || !emulation_->GetEngine()->IsTapeChanged())
   {
      action();
      return;
   }
   dialogs_.Ask(Tr("The tape was modified, and not saved.\nContinue, and lose the changes ?"), Tr("Continue"), Tr("Cancel"), std::move(action));
}

///////////////////////////////////////////////////
// Menu of the gamepad

void UserInterface::ToggleGamepadMenu()
{
   // Start also ends a text, and saves in the file dialog
   if (!initialised_ || dialogs_.IsOpen() || navigation_.IsTyping()) return;
   if (gamepad_ui_)
   {
      LeaveGamepadMenu();
      return;
   }
   gamepad_ui_ = true;
   all_menus_ = false;
   first_line_ = true;
   keep_debugger_ = debugger_.IsOpen();
   peripherals_.Close();
}

void UserInterface::LeaveGamepadMenu()
{
   // Asks about a machine changed : the menu stays until the answer
   if (settings_dialog_.IsOpen())
   {
      settings_dialog_.Cancel();
      if (settings_dialog_.IsOpen()) return;
   }
   gamepad_ui_ = false;
   media_browser_.Close();
   cpc_keyboard_.Close();
   peripherals_.Close();
   if (!keep_debugger_) debugger_.Close();
   tape_window_open_ = false;
   PauseForMenu(false);
}

void UserInterface::PauseForMenu(bool pause)
{
   if (pause == paused_by_menu_) return;
   // Paused by the user : stays paused
   if (pause && !emulation_->EmulationRun()) return;
   paused_by_menu_ = pause;
   if (emulation_->EmulationRun() == pause) emulation_->Pause();
}

std::string UserInterface::GetMediaName() const
{
   const std::string name = std::filesystem::u8path(current_media_).stem().u8string();
   return name.empty() ? "Sugarbox" : name;
}

std::string UserInterface::GetStatePath() const
{
   std::string name = std::filesystem::u8path(current_media_).filename().u8string();
   if (name.empty()) name = "Sugarbox";
   return (std::filesystem::u8path(host_->GetUserFolder()) / "States" / std::filesystem::u8path(name + ".sna")).u8string();
}

void UserInterface::DrawGamepadMenu()
{
   if (!gamepad_ui_)
   {
      menu_shown_ = false;
      return;
   }
   // A window opened from the menu : B comes back to the menu. The game runs behind the keyboard and the tape recorder.
   const bool debugging = debugger_.IsOpen() && !keep_debugger_;
   if (media_browser_.IsOpen() || cpc_keyboard_.IsOpen() || settings_dialog_.IsOpen() || peripherals_.IsOpen() || tape_window_open_ || debugging)
   {
      if (menu_shown_) ImGui::SetNavCursorVisible(true);
      menu_shown_ = false;
      PauseForMenu(media_browser_.IsOpen() || settings_dialog_.IsOpen());
      // B leaves first what is changed : a slider, a list, a question
      if (!popup_open_ && !dialogs_.IsOpen() && !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
      {
         if (settings_dialog_.IsOpen()) settings_dialog_.Cancel();
         media_browser_.Close();
         cpc_keyboard_.Close();
         peripherals_.Close();
         if (debugging) debugger_.Close();
         tape_window_open_ = false;
      }
      return;
   }
   PauseForMenu(true);

   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   const float font = ImGui::GetFontSize();
   ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
   ImGui::SetNextWindowViewport(viewport->ID);
   const bool appearing = !menu_shown_;
   menu_shown_ = true;
   if (appearing) ImGui::SetNextWindowFocus();
   leave_menu_ = false;
   // Two windows : each remembers where its cursor is
   if (ImGui::Begin(all_menus_ ? "Sugarbox###allmenus" : "Sugarbox###gamepadmenu", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings
      | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking))
   {
      const bool back = !appearing && !popup_open_ && !dialogs_.IsOpen() && !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
      if (all_menus_)
      {
         if (ImGui::MenuItem(Tr("Back to the menu")) || back)
         {
            all_menus_ = false;
            menu_shown_ = false;
         }
         if (appearing)
         {
            // The line it was on, but the first one when it opens from the game
            if (first_line_) ImGui::SetKeyboardFocusHere(-1);
            else ImGui::SetItemDefaultFocus();
            ImGui::SetNavCursorVisible(true);
            first_line_ = false;
         }
         ImGui::Separator();
         DrawMenus();
      }
      else
      {
         DrawMainMenu(appearing);
         if (back) leave_menu_ = true;
      }
      ImGui::TextDisabled("%s", Tr(kMenuHelp));
   }
   ImGui::End();
   if (leave_menu_) LeaveGamepadMenu();
}

void UserInterface::DrawMainMenu(bool appearing)
{
   const float font = ImGui::GetFontSize();
   const ImVec2 size(std::max(font * 18.0f, ImGui::CalcTextSize(Tr(kMenuHelp)).x), font * 1.9f);
   if (!current_media_.empty()) ImGui::TextDisabled("%s", std::filesystem::u8path(current_media_).filename().u8string().c_str());
   if (ImGui::Button(Tr("Back to the game"), size)) leave_menu_ = true;
   if (appearing)
   {
      // The line it was on, but the first one when it opens from the game
      if (first_line_) ImGui::SetKeyboardFocusHere(-1);
      else ImGui::SetItemDefaultFocus();
      ImGui::SetNavCursorVisible(true);
      first_line_ = false;
   }
   if (ImGui::Button(Tr("Media browser"), size)) media_browser_.Open();
   if (ImGui::Button(Tr("CPC keyboard"), size)) cpc_keyboard_.Open();
   if (ImGui::Button(Tr("Tape recorder"), size)) tape_window_open_ = true;
   const std::string state = GetStatePath();
   std::error_code error;
   if (ImGui::Button(Tr("Save the state"), size))
   {
      std::filesystem::create_directories(std::filesystem::u8path(state).parent_path(), error);
      ShowMessage(emulation_->SaveSnapshotNow(state.c_str()) ? Tr("State saved") : Tr("The state could not be saved"));
      leave_menu_ = true;
   }
   ImGui::BeginDisabled(!std::filesystem::exists(std::filesystem::u8path(state), error));
   if (ImGui::Button(Tr("Load the state"), size))
   {
      ShowMessage(emulation_->LoadSnapshot(state.c_str()) ? Tr("State loaded") : Tr("The state could not be loaded"));
      leave_menu_ = true;
   }
   ImGui::EndDisabled();
   if (ImGui::Button(Tr("Power off and on"), size))
   {
      emulation_->HardReset();
      leave_menu_ = true;
   }
   if (ImGui::Button(Tr("All the menus"), size))
   {
      all_menus_ = true;
      first_line_ = true;
      menu_shown_ = false;
   }
   if (ImGui::Button(Tr("Settings"), size)) settings_dialog_.Open();
   if (ImGui::Button(Tr("Exit"), size)) host_->Quit();
}

void UserInterface::OpenDialog(DialogKind kind, int drive)
{
   // Without the dialogs of the system, the media browser is the best way to choose a media
   if (kind == DLG_OPEN_MEDIA && (single_window_ || gamepad_ui_))
   {
      media_browser_.Open();
      return;
   }
   // Freed by the callback, which is always called (once)
   auto* request = new DialogRequest{ this, kind, drive };
   switch (kind)
   {
   case DLG_OPEN_MEDIA:
      dialogs_.OpenFile(DialogCallback, request, media_filters_.data(), static_cast<int>(media_filters_.size()));
      break;
   case DLG_RUN_SCRIPT:
      dialogs_.OpenFile(DialogCallback, request, kScriptFilters, 2);
      break;
   case DLG_INSERT_DISK:
      dialogs_.OpenFile(DialogCallback, request, disk_load_filters_.data(), static_cast<int>(disk_load_filters_.size()));
      break;
   case DLG_SAVE_DISK:
      dialogs_.SaveFile(DialogCallback, request, disk_save_filters_.data(), static_cast<int>(disk_save_filters_.size()), GetMediaName());
      break;
   case DLG_INSERT_TAPE:
      dialogs_.OpenFile(DialogCallback, request, kTapeLoadFilters, 2);
      break;
   case DLG_SAVE_TAPE:
      dialogs_.SaveFile(DialogCallback, request, kTapeSaveFilters, kNbTapeSaveFormats, GetMediaName());
      break;
   case DLG_LOAD_SNA:
      dialogs_.OpenFile(DialogCallback, request, kSnaFilters, 2);
      break;
   case DLG_SAVE_SNA:
      dialogs_.SaveFile(DialogCallback, request, kSnaFilters, 1, GetMediaName());
      break;
   case DLG_LOAD_SNR:
      dialogs_.OpenFile(DialogCallback, request, kSnrFilters, 2);
      break;
   case DLG_RECORD_SNR:
      dialogs_.SaveFile(DialogCallback, request, kSnrFilters, 1, GetMediaName());
      break;
   case DLG_LOAD_CPR:
      dialogs_.OpenFile(DialogCallback, request, kCprFilters, 2);
      break;
   case DLG_SAVE_SCREENSHOT:
      dialogs_.SaveFile(DialogCallback, request, kPngFilters, 1, GetMediaName());
      break;
   }
}

// May be called from another thread : the file is only queued for the main thread
void SDLCALL UserInterface::DialogCallback(void* userdata, const char* const* filelist, int filter)
{
   DialogRequest* request = static_cast<DialogRequest*>(userdata);
   if (filelist == nullptr)
   {
      SDL_Log("File dialog error : %s", SDL_GetError());
   }
   else if (filelist[0] != nullptr)
   {
      std::lock_guard<std::mutex> lock(request->ui->results_mutex_);
      request->ui->results_.push_back({ request->kind, request->drive, filelist[0], filter });
   }
   delete request;
}

void UserInterface::HandleDialogResults()
{
   std::vector<DialogResult> results;
   {
      std::lock_guard<std::mutex> lock(results_mutex_);
      results.swap(results_);
   }
   for (const auto& result : results)
   {
      HandleDialogResult(result);
   }
}

void UserInterface::HandleDialogResult(const DialogResult& result)
{
   std::string path = result.path;
   const std::string extension = LowerExtension(path);
   // Chosen with the gamepad : back to the game with what was loaded, but the menu stays after something is saved
   if (gamepad_ui_)
   {
      switch (result.kind)
      {
      case DLG_SAVE_DISK:
      case DLG_SAVE_TAPE:
      case DLG_SAVE_SNA:
      case DLG_SAVE_SCREENSHOT:
         break;
      default:
         LeaveGamepadMenu();
         break;
      }
   }

   switch (result.kind)
   {
   case DLG_OPEN_MEDIA:
      host_->LoadMedia(path);
      break;

   case DLG_RUN_SCRIPT:
   {
      std::filesystem::path script = std::filesystem::u8path(path);
      emulation_->AddScript(script);
      break;
   }

   case DLG_INSERT_DISK:
      BeforeDiskChange(result.drive, [this, path, drive = result.drive]() {
         if (emulation_->LoadDisk(path.c_str(), drive) == 0) AddRecent(path);
      });
      break;

   case DLG_SAVE_DISK:
   {
      // The format : the filter chosen, unless the extension typed is the one of another format
      FormatType* format = nullptr;
      if (result.filter >= 0 && result.filter < static_cast<int>(disk_save_formats_.size()))
      {
         format = disk_save_formats_[result.filter];
      }
      if (!extension.empty() && (format == nullptr || extension != FirstExtension(format->GetFormatExt())))
      {
         for (const auto& candidate : disk_save_formats_)
         {
            if (extension == FirstExtension(candidate->GetFormatExt()))
            {
               format = candidate;
               break;
            }
         }
      }
      if (format == nullptr && !disk_save_formats_.empty()) format = disk_save_formats_[0];
      if (format == nullptr) break;
      if (extension.empty()) path += "." + FirstExtension(format->GetFormatExt());
      emulation_->SaveDiskAs(result.drive, path.c_str(), format);
      ReportSaved(path);
      break;
   }

   case DLG_INSERT_TAPE:
      BeforeTapeChange([this, path]() {
         if (emulation_->LoadTape(path.c_str()) == 0) AddRecent(path);
      });
      break;

   case DLG_SAVE_TAPE:
   {
      int index = result.filter;
      if (index < 0 || index >= kNbTapeSaveFormats || (!extension.empty() && extension != kTapeSaveFilters[index].pattern))
      {
         index = 0;
         for (int i = 0; i < kNbTapeSaveFormats; i++)
         {
            if (extension == kTapeSaveFilters[i].pattern)
            {
               index = i;
               break;
            }
         }
      }
      if (extension.empty()) path += std::string(".") + kTapeSaveFilters[index].pattern;
      emulation_->SaveTapeAs(path.c_str(), kTapeSaveFormats[index]);
      ReportSaved(path);
      break;
   }

   case DLG_LOAD_SNA:
      emulation_->LoadSnapshot(path.c_str());
      AddRecent(path);
      break;

   case DLG_SAVE_SNA:
      if (extension.empty()) path += ".sna";
      if (gamepad_ui_)
      {
         // The game waits behind the menu : saved now, not once it goes on
         emulation_->SaveSnapshotNow(path.c_str());
         ReportSaved(path);
      }
      else emulation_->SaveSnapshot(path.c_str());
      break;

   case DLG_LOAD_SNR:
      emulation_->LoadSnr(path.c_str());
      AddRecent(path);
      break;

   case DLG_RECORD_SNR:
      if (extension.empty()) path += ".snr";
      emulation_->RecordSnr(path.c_str());
      break;

   case DLG_LOAD_CPR:
      if (extension == "xpr") emulation_->LoadXpr(path.c_str());
      else emulation_->LoadCpr(path.c_str());
      AddRecent(path);
      break;

   case DLG_SAVE_SCREENSHOT:
      if (extension != "png") path += ".png";
      Screenshot(path);
      break;
   }
}

///////////////////////////////////////////////////
// Screenshots

void UserInterface::ReportSaved(const std::string& path)
{
   if (!gamepad_ui_) return;
   const std::filesystem::path file = std::filesystem::u8path(path);
   std::error_code error;
   const bool saved = std::filesystem::is_regular_file(file, error) && std::filesystem::file_size(file, error) > 0 && !error;
   ShowMessage(saved ? TrFormat("Saved : %s", file.filename().u8string().c_str()) : TrFormat("Could not write %s", path.c_str()));
}

void UserInterface::ShowMessage(const std::string& message)
{
   // At most 4 notifications : the oldest goes
   if (toasts_.size() >= 4) toasts_.erase(toasts_.begin());
   toasts_.push_back({ message, SDL_GetTicks() });
}

// Notifications : at the bottom right of the emulated screen, the newest at the bottom, fading out
void UserInterface::DrawToasts()
{
   const Uint64 now = SDL_GetTicks();
   const Uint64 kShown = 4000, kFade = 600;
   toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [&](const Toast& toast) { return now - toast.start >= kShown; }), toasts_.end());
   if (toasts_.empty()) return;

   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   const float scale = ImGui::GetIO().DisplayFramebufferScale.y > 0.0f ? ImGui::GetIO().DisplayFramebufferScale.y : 1.0f;
   const float margin = ImGui::GetFontSize();
   float y = viewport->Pos.y + viewport->Size.y - bottom_margin_ / scale - margin;
   for (size_t i = toasts_.size(); i-- > 0;)
   {
      const Toast& toast = toasts_[i];
      const Uint64 age = now - toast.start;
      const float alpha = age > kShown - kFade ? static_cast<float>(kShown - age) / kFade : 1.0f;
      ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + viewport->Size.x - margin, y), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
      ImGui::SetNextWindowBgAlpha(0.9f * alpha);
      ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
      ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, ImGui::GetStyle().FrameRounding * 1.5f);
      char name[32];
      std::snprintf(name, sizeof(name), "##toast%zu", i);
      const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings
         | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoDocking;
      ImGui::SetNextWindowViewport(viewport->ID);
      if (ImGui::Begin(name, nullptr, flags))
      {
         const ImVec2 at = ImGui::GetCursorScreenPos();
         const float bar = ImGui::GetTextLineHeight();
         ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + 3.0f, at.y + bar), UiStyle::Accent(alpha));
         ImGui::Indent(8.0f);
         ImGui::TextUnformatted(toast.text.c_str());
         ImGui::Unindent(8.0f);
         y -= ImGui::GetWindowHeight() + margin * 0.4f;
      }
      ImGui::End();
      ImGui::PopStyleVar(2);
   }
}

// Toolbar under the menu bar : the actions used most, as icons
void UserInterface::DrawToolbar()
{
   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   const ImGuiStyle& style = ImGui::GetStyle();
   const float top = top_margin_ / (ImGui::GetIO().DisplayFramebufferScale.y > 0.0f ? ImGui::GetIO().DisplayFramebufferScale.y : 1.0f);
   const float height = ImGui::GetFrameHeight() + style.FramePadding.y * 2.0f;
   ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + top));
   ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, height));
   ImGui::SetNextWindowViewport(viewport->ID);
   ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(style.WindowPadding.x, style.FramePadding.y));
   ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.0f, 1.0f));
   ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
   ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemSpacing.x * 0.5f, style.ItemSpacing.y));
   ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
   const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
      | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoDocking;
   if (ImGui::Begin("##toolbar", nullptr, flags))
   {
      top_margin_ += static_cast<int>(height * ImGui::GetIO().DisplayFramebufferScale.y);
      EmulatorEngine* engine = emulation_->GetEngine();
      using UiStyle::Icon;
      auto same_line = []() { ImGui::SameLine(); };

      if (UiStyle::IconButton("##open", Icon::Open, "Media browser : disks with their catalogue, tapes, snapshots, cartridges\nRight click : system file dialog", true, media_browser_.IsOpen()))
      {
         media_browser_.Open();
      }
      if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) OpenDialog(DLG_OPEN_MEDIA);
      same_line();
      UiStyle::ToolbarSeparator();
      same_line();
      if (UiStyle::IconButton("##power", Icon::Power, "Power off and on")) emulation_->HardReset();
      same_line();
      const bool running = emulation_->EmulationRun();
      if (UiStyle::IconButton("##pause", running ? Icon::Pause : Icon::Play, running ? Tr("Pause") : Tr("Run"), true, !running)) emulation_->Pause();
      same_line();
      const bool turbo = IsSpeed(SPEED_FULL, 0);
      if (UiStyle::IconButton("##turbo", Icon::Turbo, turbo ? Tr("Back to the normal speed") : Tr("Maximum speed"), true, turbo))
      {
         if (turbo) RestoreSpeed();
         else SetSpeed(SPEED_FULL, 0);
      }
      same_line();
      UiStyle::ToolbarSeparator();
      same_line();

      const bool fdc_present = engine->GetSettings() == nullptr || engine->GetSettings()->FDCPlugged();
      for (int drive = 0; drive < 2; drive++)
      {
         const char* path = emulation_->IsDiskPresent(drive) ? engine->GetFDC()->GetDiskPath(drive) : nullptr;
         const std::string tooltip = TrFormat("Drive %c : %s\nClick : insert a disk. Or drop a disk file here.", 'A' + drive,
            (path != nullptr && path[0] != 0) ? std::filesystem::u8path(path).filename().u8string().c_str() : Tr("no disk"));
         const ImVec2 at = ImGui::GetCursorScreenPos();
         const float button = ImGui::GetFrameHeight();
         drive_button_min_[drive] = ImVec2(at.x - viewport->Pos.x, at.y - viewport->Pos.y);
         drive_button_max_[drive] = ImVec2(drive_button_min_[drive].x + button, drive_button_min_[drive].y + button);
         if (UiStyle::IconButton(drive == 0 ? "##diska" : "##diskb", Icon::Disk, tooltip.c_str(), fdc_present, path != nullptr && path[0] != 0,
            drive == 0 ? "A" : "B"))
         {
            OpenDialog(DLG_INSERT_DISK, drive);
         }
         // A file dragged over the button : it goes to this drive
         if (dragging_ && DriveAt(drag_position_.x, drag_position_.y) == drive)
         {
            ImGui::GetWindowDrawList()->AddRect(at, ImVec2(at.x + button, at.y + button), UiStyle::Accent(), style.FrameRounding, 0, 2.0f);
         }
         same_line();
      }
      const bool tape = engine->GetTape()->IsTapeInserted();
      if (UiStyle::IconButton("##tape", Icon::Tape, Tr("Tape recorder"), true, tape || tape_window_open_)) tape_window_open_ = !tape_window_open_;
      same_line();
      const bool playing = engine->GetTape()->IsPlayOn();
      if (UiStyle::IconButton("##tapeplay", playing ? Icon::Stop : Icon::Play, playing ? Tr("Stop the tape") : Tr("Play the tape"), tape))
      {
         if (playing) emulation_->TapeStop();
         else emulation_->TapePlay();
      }
      same_line();
      UiStyle::ToolbarSeparator();
      same_line();

      const bool quick_available = engine->IsQuickSnapAvailable();
      if (UiStyle::IconButton("##quicksave", Icon::QuickSave, "Quick save (snapshot)", quick_available)) emulation_->QuickSavesnapshot();
      same_line();
      if (UiStyle::IconButton("##quickload", Icon::QuickLoad, "Quick load (snapshot)", quick_available)) emulation_->QuickLoadsnapshot();
      same_line();
      if (UiStyle::IconButton("##screenshot", Icon::Camera, "Screenshot (F12)\nShift+click : as shown, with the display effects"))
      {
         QuickScreenshot(ImGui::GetIO().KeyShift);
      }
      same_line();

      // On the right : sound, full screen, debugger, settings
      const float buttons = 5.0f;
      const float right = ImGui::GetWindowContentRegionMax().x - buttons * ImGui::GetFrameHeight() - (buttons - 1.0f) * ImGui::GetStyle().ItemSpacing.x;
      if (right > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(right);
      const bool muted = sound_->IsMuted();
      if (UiStyle::IconButton("##mute", muted ? Icon::Mute : Icon::Sound, muted ? Tr("Sound on") : Tr("Mute"), true, muted))
      {
         sound_->Mute(!muted);
         host_->GetSettings().mute = !muted;
      }
      same_line();
      if (UiStyle::IconButton("##keyboard", Icon::Keyboard, Tr("CPC keyboard"), true, cpc_keyboard_.IsOpen())) cpc_keyboard_.Open();
      same_line();
      if (UiStyle::IconButton("##fullscreen", Icon::FullScreen, "Full screen (Alt+Enter)", true, host_->IsFullScreen())) host_->ToggleFullScreen();
      same_line();
      if (UiStyle::IconButton("##debugger", Icon::Debug, "Debugger")) open_debugger_ = true;
      same_line();
      if (UiStyle::IconButton("##settings", Icon::Settings, "Settings")) settings_dialog_.Open();
   }
   ImGui::End();
   ImGui::PopStyleColor();
   ImGui::PopStyleVar(4);
}

// The speed of the settings (after the maximum speed of the toolbar)
void UserInterface::RestoreSpeed()
{
   const AppSettings& settings = host_->GetSettings();
   switch (settings.limit_speed)
   {
   case 'V': SetSpeed(SPEED_VSYNC, 0); break;
   case 'S': SetSpeed(SPEED_SOUND, 0); break;
   case 'C': SetSpeed(SPEED_CUSTOM, settings.speed); break;
   default: SetSpeed(SPEED_GSYNC, 0); break;
   }
}

void UserInterface::Screenshot(const std::string& path, bool shown)
{
   std::vector<unsigned char> rgba;
   int width = 0, height = 0;
   const bool captured = shown ? display_->CaptureShownRGBA(rgba, width, height) : display_->CaptureFrameRGBA(rgba, width, height);
   if (captured && ImageWriter::SavePng(path.c_str(), rgba.data(), width, height))
   {
      ShowMessage(TrFormat("Screenshot : %s", std::filesystem::u8path(path).filename().u8string().c_str()));
   }
   else
   {
      ShowMessage(TrFormat("Screenshot failed : %s", path.c_str()));
   }
}

void UserInterface::QuickScreenshot(bool shown)
{
   const std::filesystem::path folder = std::filesystem::u8path(host_->GetSettings().GetScreenshotFolder());
   std::error_code error;
   std::filesystem::create_directories(folder, error);

   // Sugarbox_YYYYMMDD_HHMMSS(_n).png
   SDL_Time now = 0;
   SDL_DateTime date = {};
   SDL_GetCurrentTime(&now);
   SDL_TimeToDateTime(now, &date, true);
   char name[64];
   std::snprintf(name, sizeof(name), "Sugarbox_%04d%02d%02d_%02d%02d%02d", date.year, date.month, date.day, date.hour, date.minute, date.second);
   std::filesystem::path path = folder / (std::string(name) + ".png");
   for (int index = 2; std::filesystem::exists(path, error); index++)
   {
      path = folder / (std::string(name) + "_" + std::to_string(index) + ".png");
   }
   Screenshot(path.u8string(), shown);
}

void UserInterface::DrawDrivePanel(int drive)
{
   EmulatorEngine* engine = emulation_->GetEngine();
   ImGui::SeparatorText(drive == 0 ? Tr("Drive A") : Tr("Drive B"));
   if (emulation_->IsDiskPresent(drive))
   {
      const char* path = engine->GetFDC()->GetDiskPath(drive);
      if (path != nullptr && path[0] != 0)
      {
         ImGui::TextUnformatted(std::filesystem::u8path(path).filename().u8string().c_str());
         if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", path);
      }
      // Head : the track under it, the side, the sector last read
      ImGui::TextDisabled("%s %02d   %s %d   %s #%02X", Tr("Track"), engine->GetFDC()->GetCurrentTrack(drive), Tr("Side"),
         engine->GetFDC()->GetCurrentSide(drive), Tr("Sector"), engine->GetFDC()->GetCurrentSector(drive) & 0xFF);
      bool protection = engine->GetFDC()->IsDiskWriteProtected(drive);
      if (ImGui::Checkbox(Tr("Write protected"), &protection))
      {
         const Emulation::CommandLock lock(emulation_);
         engine->GetFDC()->SetWriteProtection(protection, drive);
      }
      if (engine->IsDiskModified(drive)) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%s", Tr("Modified, not saved"));
   }
   else
   {
      ImGui::TextDisabled("%s", Tr("No disk"));
   }
   ImGui::Separator();
   DrawDiskMenu(drive);
}

void UserInterface::DrawTapeWindow()
{
   if (!tape_window_open_) return;
   const float font = ImGui::GetFontSize();
   ImGui::SetNextWindowSize(ImVec2(font * 24.0f, font * 22.0f), ImGuiCond_FirstUseEver);
   const std::string title = std::string(Tr("Tape recorder")) + "###taperecorder";
   if (ImGui::Begin(title.c_str(), &tape_window_open_, gamepad_ui_ ? 0 : ImGuiWindowFlags_NoFocusOnAppearing))
   {
      CTape* tape = emulation_->GetEngine()->GetTape();
      const bool inserted = tape->IsTapeInserted();
      const std::string path = inserted ? tape->GetTapePath() : std::string();
      if (inserted)
      {
         ImGui::TextUnformatted(path.empty() ? Tr("Tape") : std::filesystem::u8path(path).filename().u8string().c_str());
         if (!path.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", path.c_str());
      }
      else
      {
         ImGui::TextDisabled("%s", Tr("No tape"));
      }

      // Counter, and the position on the tape : a click on the bar winds the tape there
      const unsigned int counter = tape->GetCounter();
      const unsigned int length = tape->LengthOfTape();
      ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.8f);
      ImGui::Text("%02u:%02u", counter / 60, counter % 60);
      ImGui::PopFont();
      ImGui::SameLine();
      ImGui::AlignTextToFramePadding();
      ImGui::TextDisabled("/ %02u:%02u   %s", length / 60, length % 60,
         tape->IsRecordOn() ? Tr("Recording") : (tape->IsPlayOn() ? Tr("Playing") : Tr("Stopped")));
      ImGui::ProgressBar(length > 0 ? static_cast<float>(counter) / length : 0.0f, ImVec2(-FLT_MIN, font * 0.5f), "");
      if (inserted && length > 0 && ImGui::IsItemHovered())
      {
         const float fraction = (ImGui::GetIO().MousePos.x - ImGui::GetItemRectMin().x) / ImGui::GetItemRectSize().x;
         const unsigned int target = static_cast<unsigned int>(SDL_clamp(fraction, 0.0f, 1.0f) * length);
         ImGui::SetTooltip("%02u:%02u", target / 60, target % 60);
         if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
         {
            const Emulation::CommandLock lock(emulation_);
            tape->SetTapePosition(target);
         }
      }

      // Keys of the recorder
      using UiStyle::Icon;
      if (UiStyle::IconButton("##rewind", Icon::Rewind, Tr("Rewind"), inserted)) emulation_->TapeRewind();
      ImGui::SameLine();
      if (UiStyle::IconButton("##play", Icon::Play, Tr("Play"), inserted, tape->IsPlayOn() && !tape->IsRecordOn())) emulation_->TapePlay();
      ImGui::SameLine();
      if (UiStyle::IconButton("##pause", Icon::Pause, Tr("Pause"), inserted)) emulation_->TapePause();
      ImGui::SameLine();
      if (UiStyle::IconButton("##stop", Icon::Stop, Tr("Stop"), inserted)) emulation_->TapeStop();
      ImGui::SameLine();
      if (UiStyle::IconButton("##forward", Icon::Turbo, Tr("Fast forward"), inserted)) emulation_->TapeFastForward();
      ImGui::SameLine();
      if (UiStyle::IconButton("##record", Icon::Record, Tr("Record"), true, tape->IsRecordOn())) emulation_->TapeRecord();
      ImGui::SameLine();
      UiStyle::ToolbarSeparator();
      ImGui::SameLine();
      if (UiStyle::IconButton("##insert", Icon::Open, Tr("Insert a tape..."))) OpenDialog(DLG_INSERT_TAPE);
      if (gamepad_ui_ && ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(-1);
      ImGui::SameLine();
      if (UiStyle::IconButton("##save", Icon::QuickSave, Tr("Save the tape as..."), inserted)) OpenDialog(DLG_SAVE_TAPE);
      ImGui::SameLine();
      if (UiStyle::IconButton("##eject", Icon::Eject, Tr("Eject"), inserted))
      {
         BeforeTapeChange([this, tape]() {
            const Emulation::CommandLock lock(emulation_);
            tape->Eject();
         });
      }

      // Blocks : read again under the lock when the tape changes
      const int count = inserted ? tape->GetNbBlocks() : 0;
      if (count != tape_blocks_count_ || path != tape_blocks_path_)
      {
         const Emulation::CommandLock lock(emulation_);
         tape_blocks_.clear();
         tape_blocks_count_ = tape->IsTapeInserted() ? tape->GetNbBlocks() : 0;
         tape_blocks_path_ = path;
         for (int block = 0; block < tape_blocks_count_; block++)
         {
            const char* text = tape->GetTextBlock(block);
            tape_blocks_.emplace_back(text != nullptr ? text : std::string(Tr("Block")) + " " + std::to_string(block), tape->GetBlockPosition(block));
         }
      }
      ImGui::SeparatorText(Tr("Blocks"));
      if (tape_blocks_.empty())
      {
         ImGui::TextDisabled("%s", Tr("No block"));
      }
      else if (ImGui::BeginChild("##blocks", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened))
      {
         // The block under the head : the last one that starts before the counter
         int current = -1;
         for (int block = 0; block < static_cast<int>(tape_blocks_.size()); block++)
         {
            if (tape_blocks_[block].second <= static_cast<int>(counter)) current = block;
         }
         for (int block = 0; block < static_cast<int>(tape_blocks_.size()); block++)
         {
            const int position = tape_blocks_[block].second;
            char label[320];
            std::snprintf(label, sizeof(label), "%02d:%02d   %s##block%d", position / 60, position % 60, tape_blocks_[block].first.c_str(), block);
            if (ImGui::Selectable(label, block == current))
            {
               const Emulation::CommandLock lock(emulation_);
               tape->SetTapePosition(position);
            }
         }
      }
      if (!tape_blocks_.empty()) ImGui::EndChild();
   }
   ImGui::End();
}
