#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "imgui.h"

#include "DiskBuilder.h"
#include "SettingsList.h"

#include "CpcKeyboardWindow.h"
#include "DebuggerWindows.h"
#include "Dialogs.h"
#include "GamepadNavigation.h"
#include "MediaBrowser.h"
#include "PeripheralsWindow.h"
#include "SDLDisplay.h"
#include "SettingsDialog.h"

class Emulation;
class SDLSound;

// What the user interface asks to the application
class IUserInterfaceHost : public ISettingsHost
{
public:
   // drive : the drive of a disk. restart : the machine is switched off and on before a disk or a tape, whose program
   // starts whatever was running
   virtual void LoadMedia(const std::string& path, int drive = 0, bool restart = false) = 0;
   virtual void ToggleFullScreen() = 0;
   virtual bool IsFullScreen() = 0;
   virtual void Quit() = 0;
   // Folder where the emulator writes its own files (Sugarbox.ini...)
   virtual std::string GetUserFolder() = 0;
};

// Menu bar, status bar and file dialogs of the SDL frontend, drawn with Dear ImGui over the
// emulated screen. Everything here runs on the main thread, but the file dialog callbacks.
class UserInterface : public IDisplayOverlay
{
public:
   struct Statistics
   {
      unsigned int speed = 0;
      double emulated_frames = 0.0;
      double shown_frames = 0.0;
   };

   // layout_file : where the places of the windows are kept (nullptr : not kept)
   // single_window : everything stays in the main window, with larger texts, and the media are chosen in the media
   // browser (gamescope shows one window at a time, and has no file dialog)
   bool Init(SDL_Window* window, SDLDisplay* display, Emulation* emulation, SDLSound* sound, IUserInterfaceHost* host, float scale,
      const char* layout_file, bool single_window = false);
   void Shutdown();

   bool IsReady() const { return initialised_; }

   // Start, or Back (View, Select), on a gamepad : opens the menu made for it, or goes back to the game
   void ToggleGamepadMenu();
   // The gamepads drive the interface, not the CPC
   bool UsesGamepad() const { return gamepad_ui_ || dialogs_.IsOpen(); }
   // The media just loaded : the states of the gamepad menu are kept for each media
   void SetCurrentMedia(const std::string& path) { current_media_ = path; }

   void ProcessEvent(const SDL_Event& event);
   // A file dropped at (x, y) of the main window (pixels of the window) : the drive of the toolbar button under it,
   // else -1
   int DriveAt(float x, float y) const;
   // A text is edited in the interface, or one of its windows has the focus : the keys are not
   // for the emulated keyboard
   bool WantsKeyboard() const;
   // The pointer is over one of the windows of the interface : the mouse is not for the CPC
   bool WantsMouse() const;
   // Shown for a few seconds in the status bar
   void Notify(const std::string& message) { ShowMessage(message); }
   // The emulation stopped (any thread) : the debugger shows where, and opens if asked
   void NotifyStop(bool open_debugger) { debugger_.NotifyStop(open_debugger); }
   void OpenDebugger() { open_debugger_ = true; }
   // A key waited for by the settings (key of a joystick) : true when taken
   bool CaptureKey(SDL_Scancode code) { return settings_dialog_.CaptureKey(code); }

   // Builds the interface of the next frame shown
   void BuildFrame(const Statistics& statistics);
   // The windows of the interface that are system windows of their own (debugger...) : after the
   // main window is presented. They never wait for the screen refresh.
   void RenderPlatformWindows();
   // Height (pixels) taken at the top and at the bottom of the window : the emulated screen is
   // shown between them
   int GetTopMargin() const { return top_margin_; }
   int GetBottomMargin() const { return bottom_margin_; }

   // Files chosen in the dialogs since the last call
   void HandleDialogResults();

   // Screenshot in the pictures folder (Pictures/Sugarbox), named after the date. shown : as the display shaders
   // draw it, at the size shown (else the picture of the CPC, 768 x 544)
   void QuickScreenshot(bool shown = false);

   // The media in the drive / the tape player is about to be replaced : the action runs now, or once the user accepts
   // to lose the changes
   void BeforeDiskChange(int drive, std::function<void()> action);
   void BeforeTapeChange(std::function<void()> action);

   // IDisplayOverlay
   void Prepare(SDL_GPUCommandBuffer* command_buffer) override;
   void Draw(SDL_GPUCommandBuffer* command_buffer, SDL_GPURenderPass* render_pass) override;

protected:
   enum DialogKind
   {
      DLG_OPEN_MEDIA,
      DLG_RUN_SCRIPT,
      DLG_INSERT_DISK,
      DLG_SAVE_DISK,
      DLG_INSERT_TAPE,
      DLG_SAVE_TAPE,
      DLG_LOAD_SNA,
      DLG_SAVE_SNA,
      DLG_LOAD_SNR,
      DLG_RECORD_SNR,
      DLG_LOAD_CPR,
      DLG_SAVE_SCREENSHOT,
   };
   struct DialogRequest
   {
      UserInterface* ui;
      DialogKind kind;
      int drive;
   };
   struct DialogResult
   {
      DialogKind kind;
      int drive;
      std::string path;
      int filter;
   };

   void OpenDialog(DialogKind kind, int drive = 0);
   // File name proposed for what is saved : the one of the media loaded, without extension
   std::string GetMediaName() const;
   static void SDLCALL DialogCallback(void* userdata, const char* const* filelist, int filter);
   void HandleDialogResult(const DialogResult& result);
   void DrawGamepadMenu();
   void LeaveGamepadMenu();
   // The game waits while the menu of the gamepad is over it
   void PauseForMenu(bool pause);
   // Snapshot of the gamepad menu, for the current media
   std::string GetStatePath() const;
   void Screenshot(const std::string& path, bool shown = false);
   // Shown for a few seconds in the status bar
   void ShowMessage(const std::string& message);

   // Menu of the gamepad : tells that the file is written, or not
   void ReportSaved(const std::string& path);

   void DrawMenuBar();
   // The menus of the bar, also in the menu of the gamepad
   void DrawMenus();
   void DrawMainMenu(bool appearing);
   void DrawToolbar();
   // Notifications (ShowMessage)
   void DrawToasts();
   void RestoreSpeed();
   void HandleBrowserAction(const MediaBrowser::Action& action);
   void AddRecent(const std::string& path);
   void DrawDiskMenu(int drive);
   // Panel of a drive (click on its light in the status bar) : the disk, the head, the write protection
   void DrawDrivePanel(int drive);
   // Tape recorder : counter, keys, blocks of the tape
   void DrawTapeWindow();
   void DrawStatusBar(const Statistics& statistics);
   // Light pen or light gun plugged : a crosshair instead of the pointer over the CPC screen (a dot while pressed)
   void DrawLightPenPointer();
   void DrawDriveStatus(int drive);
   bool IsSpeed(int limit, int speed) const;
   void SetSpeed(int limit, int speed);

   SDL_Window* window_ = nullptr;
   SDLDisplay* display_ = nullptr;
   Emulation* emulation_ = nullptr;
   SDLSound* sound_ = nullptr;
   IUserInterfaceHost* host_ = nullptr;
   bool initialised_ = false;

   int top_margin_ = 0;
   int bottom_margin_ = 0;
   bool popup_open_ = false;
   struct Toast
   {
      std::string text;
      Uint64 start;
   };
   std::vector<Toast> toasts_;

   SettingsDialog settings_dialog_;
   DebuggerWindows debugger_;
   PeripheralsWindow peripherals_;
   bool open_debugger_ = false;
   MediaBrowser media_browser_;
   CpcKeyboardWindow cpc_keyboard_;
   bool tape_window_open_ = false;
   // Blocks of the tape shown : read again when the tape changes (name, position in seconds)
   std::string tape_blocks_path_;
   int tape_blocks_count_ = -1;
   std::vector<std::pair<std::string, int>> tape_blocks_;
   // Buttons of the drives in the toolbar (relative to the main window), and the file dragged over the window
   ImVec2 drive_button_min_[2] = {}, drive_button_max_[2] = {};
   bool dragging_ = false;
   ImVec2 drag_position_ = {};

   // File dialogs : the filters must live until the dialog is closed
   DiskBuilder disk_builder_;
   std::vector<FormatType*> disk_save_formats_;
   std::vector<std::string> filter_strings_;
   std::vector<SDL_DialogFileFilter> disk_load_filters_;
   std::vector<SDL_DialogFileFilter> disk_save_filters_;
   std::string media_pattern_;
   std::vector<SDL_DialogFileFilter> media_filters_;

   bool single_window_ = false;
   bool gamepad_ui_ = false;
   bool menu_shown_ = false;
   // Menu of the gamepad : what was chosen is seen in the game
   bool leave_menu_ = false;
   // Menu of the gamepad : the menus of the menu bar are shown
   bool all_menus_ = false;
   // Opened from the game : its cursor starts on the first line
   bool first_line_ = false;
   // Open before the menu of the gamepad : it stays, behind it
   bool keep_debugger_ = false;
   bool paused_by_menu_ = false;
   std::string current_media_;
   Dialogs dialogs_;
   GamepadNavigation navigation_;

   std::mutex results_mutex_;
   std::vector<DialogResult> results_;
};
