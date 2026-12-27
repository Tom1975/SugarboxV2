#pragma once

#include <mutex>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

class Dialogs;
class Emulation;

// Peripherals window : what is plugged into the connectors of the CPC (docs/PERIPHERALS.md).
//
// A system window of its own (it can leave the main window), drawn with Dear ImGui on the main thread :
// - expansion connector : the chain of cards in order (move, unplug), the catalogue of cards to plug (click, or drag
//   and drop on the chain), the Multiface II STOP button and its paging LED ;
// - printer connector : the device, the DMP 2000 output (text or PDF) and its DIP switch, the Digiblaster level ;
// - joystick connector : COM1 and COM2, the switches closed ;
// - the settings of the devices plugged, drawn from what each device declares (IDevice::Setting).
// The machine settings keep a configuration as the default of the machine. Plugging and unplugging hold the emulation
// (Emulation::CommandLock) : the devices change between two slices.
class PeripheralsWindow
{
public:
   void Init(Dialogs* dialogs, Emulation* emulation);

   // Items of the Machine menu
   void DrawMenu();
   void Open() { open_ = true; }
   void Close() { open_ = false; }
   bool IsOpen() const { return open_; }

   // Main thread, in the ImGui frame
   // gamepad : the window takes the screen
   void Draw(bool gamepad = false);
   bool HasFocus() const { return has_focus_; }

   // Status bar : the LEDs of the devices plugged (Multiface paged in, printer output waiting)
   void DrawStatus();

protected:
   void DrawExpansion();
   void DrawSettings();
   void SetDeviceSetting(const std::string& id, const std::string& key, const std::string& value);
   void DrawPrinter();
   void DrawJoystick();
   void DrawAux();
   void DrawDefaults();

   void SetChain(const std::vector<std::string>& chain);
   void SetPrinter(const std::string& id);
   void SetJoystick(int common, const std::string& id);
   void SetAux(const std::string& id);

   // File dialogs (DMP 2000 output, file of a device setting) : the callback may come from another thread, the file is
   // handled on the main one
   enum class Output { Text, Pdf, DeviceFile };
   struct DialogRequest
   {
      PeripheralsWindow* window;
      Output output;
      std::string id;         // DeviceFile : the device and its setting
      std::string key;
      std::string pattern;    // DeviceFile : the extensions of the declaration, as SDL wants them ("rom;bin")
      SDL_DialogFileFilter filters[2];
   };
   void SaveOutput(Output output);
   void LoadDeviceFile(const std::string& id, const std::string& key, const char* patterns, bool folder);
   static void SDLCALL DialogCallback(void* userdata, const char* const* filelist, int filter);
   void HandleDialogResults();

   Dialogs* dialogs_ = nullptr;
   Emulation* emulation_ = nullptr;
   bool open_ = false;
   bool has_focus_ = false;
   std::string message_;

   std::mutex results_mutex_;
   struct DialogResult
   {
      Output output;
      std::string id;
      std::string key;
      std::string path;
   };
   std::vector<DialogResult> results_;
};
