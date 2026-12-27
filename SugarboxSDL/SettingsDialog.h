#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "AppSettings.h"

class Dialogs;
class MachineSettings;
class SettingsList;

// What the dialog needs from the application
class ISettingsHost
{
public:
   // Preferences in use
   virtual AppSettings& GetSettings() = 0;
   // The preferences changed : applied to the running emulator, and saved
   virtual void ApplySettings() = 0;
   // Machines of the CONF directory
   virtual SettingsList* GetMachines() = 0;
   // Reads the CONF directory again (a machine was added, changed or removed)
   virtual void ReloadMachines() = 0;
   // The machine the emulation runs
   virtual bool IsCurrentMachine(const MachineSettings& machine) = 0;
   // Runs this machine (power on again)
   virtual void ChangeMachine(const std::string& path) = 0;
   // Gamepads plugged in
   virtual std::vector<std::string> GetGamepadNames() = 0;
   // The display shaders shown now (the Display tab previews its values ; the settings in use when it closes)
   virtual void PreviewShader(const ShaderSettings& settings) = 0;
};

// Settings window : one tab per part. It works on a copy of the preferences : Apply and OK
// hand it over, Cancel drops it.
class SettingsDialog
{
public:
   void Init(Dialogs* dialogs, ISettingsHost* host);

   void Open();
   bool IsOpen() const { return open_; }
   // As its Cancel button : it stays open while the user is asked about the machine changed
   void Cancel();
   // The window has the keyboard : the keys are not for the CPC
   bool HasFocus() const { return open_ && has_focus_; }
   // Main thread, in the ImGui frame
   // gamepad : the window takes the screen, L1 and R1 change of tab, Y is OK and B is Cancel
   void Draw(bool gamepad = false);
   // A key pressed : true when it was waited for, to set a key of a joystick
   bool CaptureKey(SDL_Scancode code);

protected:
   void DrawEmulatorTab();
   void DrawDisplayTab();
   void DrawShaderSettings();
   void DrawInputTab();
   void DrawMachineTab();
   void DrawMachineDetail();
   void Apply();

   // Machine tab
   void ScanFiles();
   void SelectMachine(const std::string& path);
   // The action runs at once, or when the user accepts to lose the changes of the machine edited
   void ConfirmDiscardMachine(std::function<void()> action);
   bool SaveMachine();
   void DuplicateMachine(const std::string& name);
   void DeleteMachine();

   // File and folder dialogs : the result comes from another thread
   enum PathKind { PATH_SCREENSHOT_FOLDER, PATH_CARTRIDGE };
   void ShowPathDialog(PathKind kind, const char* default_location);
   static void SDLCALL PathCallback(void* userdata, const char* const* filelist, int filter);
   void HandlePathResults();

   void CloseWindow();

   Dialogs* dialogs_ = nullptr;
   ISettingsHost* host_ = nullptr;
   bool open_ = false;
   bool just_opened_ = false;
   bool has_focus_ = false;
   int tab_ = 0;
   // Gamepad : the cursor goes to the first item of the tab, not to the buttons under it
   bool focus_tab_ = false;
   bool focus_detail_ = false;

   AppSettings edited_;

   // Machine tab : a copy of the machine selected, saved with its Save button (or Apply / OK)
   std::unique_ptr<MachineSettings> machine_;
   bool machine_dirty_ = false;
   bool show_all_roms_ = false;
   std::vector<std::string> roms_;
   std::vector<std::string> keyboards_;
   char new_name_[128] = {};
   std::string new_name_error_;

   // Input tab : the key of a joystick waited for (-1 : none)
   int capture_joystick_ = -1;
   int capture_key_ = -1;

   struct PathRequest
   {
      SettingsDialog* dialog;
      PathKind kind;
   };
   std::mutex path_mutex_;
   std::vector<std::pair<PathKind, std::string>> path_results_;
};
