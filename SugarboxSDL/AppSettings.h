#pragma once

#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "ShaderSettings.h"

// Preferences of the SDL frontend, in Sugarbox.ini :
// - [Current] : the keys the core reads at startup (machine, disks), shared with the Qt
//   application
// - [SugarboxSDL] : everything else
class AppSettings
{
public:
   // Startup
   std::string startup_machine = "CONF/CPC6128PLUSEN.cfg";
   // LimitSpeed : F (full), V (VSync), S (sound), G (G-Sync), C (custom, with speed)
   char limit_speed = 'G';
   int speed = 100;
   // The disks in the drives at exit are inserted again at the next start
   bool reload_disks = false;
   // FD1_Path, FD2_Path : inserted by the core at startup
   std::string disks[2];

   // Emulator
   float volume = 1.0f;
   bool mute = false;
   bool autoload = true;
   // Language of the interface : "en", "fr", empty : the language of the system
   std::string language;
   // Empty : Pictures/Sugarbox
   std::string screenshot_dir;
   // Media loaded, the newest first (kRecentMedia at most)
   static const int kRecentMedia = 12;
   std::vector<std::string> recent_media;
   // Folder shown by the media browser (empty : the current folder)
   std::string browser_folder;

   // Display
   enum Scaling { SCALE_FIT, SCALE_INTEGER, SCALE_STRETCH };
   Scaling scaling = SCALE_FIT;
   bool smooth = false;
   // Display shaders (the Scanlines keys of the former versions are read once, if there is no shader key)
   ShaderSettings shader;
   bool start_full_screen = false;
   bool show_status_bar = true;
   bool show_toolbar = true;
   // Window at exit (-1 : not known yet)
   int window_x = -1;
   int window_y = -1;
   int window_width = -1;
   int window_height = -1;

   // Input : the two joysticks of the CPC
   enum JoystickSource { JOY_NONE, JOY_GAMEPAD, JOY_KEYBOARD };
   enum JoystickKey { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_FIRE1, KEY_FIRE2, KEY_COUNT };
   struct Joystick
   {
      JoystickSource source = JOY_NONE;
      // Gamepad, found by its name (empty : the first one not used by the other joystick)
      std::string gamepad;
      SDL_Scancode keys[KEY_COUNT] = {};
   };
   Joystick joysticks[2];

   AppSettings();

   // Missing keys keep their default value
   void Load(const char* ini_file);
   bool Save(const char* ini_file) const;

   // Folder of the screenshots taken with F12
   std::string GetScreenshotFolder() const;
   // A media loaded : first of the recent ones
   void AddRecentMedia(const std::string& path);
};
