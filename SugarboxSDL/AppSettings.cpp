#include "AppSettings.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

#include "ConfigurationManager.h"

namespace
{
   const char* kCurrent = "Current";
   const char* kSection = "SugarboxSDL";
   const char* kKeyNames[AppSettings::KEY_COUNT] = { "Up", "Down", "Left", "Right", "Fire1", "Fire2" };

   class IniReader
   {
   public:
      IniReader(ConfigurationManager& manager) : manager_(manager) {}

      std::string String(const char* section, const char* key, const std::string& default_value)
      {
         char buffer[1024];
         manager_.GetConfiguration(section, key, default_value.c_str(), buffer, sizeof(buffer));
         return buffer;
      }
      int Int(const char* section, const char* key, int default_value)
      {
         const std::string value = String(section, key, "");
         return value.empty() ? default_value : std::atoi(value.c_str());
      }
      bool Bool(const char* section, const char* key, bool default_value)
      {
         return Int(section, key, default_value ? 1 : 0) != 0;
      }
      float Float(const char* section, const char* key, float default_value)
      {
         const std::string value = String(section, key, "");
         return value.empty() ? default_value : static_cast<float>(std::atof(value.c_str()));
      }

   private:
      ConfigurationManager& manager_;
   };
}

AppSettings::AppSettings()
{
   // A gamepad plugged in is the joystick 1, without any setting
   joysticks[0].source = JOY_GAMEPAD;
   // Keyboard joystick : the arrows, Space and Left Alt
   for (auto& joystick : joysticks)
   {
      joystick.keys[KEY_UP] = SDL_SCANCODE_UP;
      joystick.keys[KEY_DOWN] = SDL_SCANCODE_DOWN;
      joystick.keys[KEY_LEFT] = SDL_SCANCODE_LEFT;
      joystick.keys[KEY_RIGHT] = SDL_SCANCODE_RIGHT;
      joystick.keys[KEY_FIRE1] = SDL_SCANCODE_SPACE;
      joystick.keys[KEY_FIRE2] = SDL_SCANCODE_LALT;
   }
}

namespace
{
   // The values of a preset are not read : the preset gives them (PRESET_CUSTOM : all the keys)
   ShaderSettings ReadShader(IniReader& ini)
   {
      const int preset = ini.Int(kSection, "ShaderPreset", -1);
      if (preset < 0)
      {
         return ShaderSettings::FromScanlines(ini.Bool(kSection, "Scanlines", false),
            SDL_clamp(ini.Int(kSection, "ScanlineBrightness", 60), 0, 100));
      }
      ShaderSettings s = ShaderSettings::FromPreset(static_cast<ShaderSettings::Preset>(SDL_clamp(preset, 0, ShaderSettings::PRESET_COUNT - 1)));
      if (s.preset != ShaderSettings::PRESET_CUSTOM) return s;
      s.beam = static_cast<ShaderSettings::Beam>(SDL_clamp(ini.Int(kSection, "ShaderBeam", s.beam), ShaderSettings::BEAM_PIXELS, ShaderSettings::BEAM_SPOT));
      s.scanline_brightness = SDL_clamp(ini.Int(kSection, "ScanlineBrightness", s.scanline_brightness), 0, 100);
      s.spot_dark = ini.Float(kSection, "SpotDark", s.spot_dark);
      s.spot_bright = ini.Float(kSection, "SpotBright", s.spot_bright);
      s.spot_width = ini.Float(kSection, "SpotWidth", s.spot_width);
      s.red_x = ini.Float(kSection, "RedX", s.red_x);
      s.red_y = ini.Float(kSection, "RedY", s.red_y);
      s.blue_x = ini.Float(kSection, "BlueX", s.blue_x);
      s.blue_y = ini.Float(kSection, "BlueY", s.blue_y);
      s.mask = static_cast<ShaderSettings::Mask>(SDL_clamp(ini.Int(kSection, "Mask", s.mask), ShaderSettings::MASK_NONE, ShaderSettings::MASK_SLOT));
      s.mask_strength = SDL_clamp(ini.Int(kSection, "MaskStrength", s.mask_strength), 0, 100);
      s.mask_pitch = ini.Float(kSection, "MaskPitch", s.mask_pitch);
      s.curvature = SDL_clamp(ini.Int(kSection, "Curvature", s.curvature), 0, 100);
      s.corner = SDL_clamp(ini.Int(kSection, "Corner", s.corner), 0, 50);
      s.vignetting = SDL_clamp(ini.Int(kSection, "Vignetting", s.vignetting), 0, 100);
      s.persistence = ini.Float(kSection, "Persistence", s.persistence);
      s.monochrome = ini.Bool(kSection, "Monochrome", s.monochrome);
      s.crt_gamma = ini.Float(kSection, "CrtGamma", s.crt_gamma);
      s.display_gamma = ini.Float(kSection, "DisplayGamma", s.display_gamma);
      s.brightness = SDL_clamp(ini.Int(kSection, "Brightness", s.brightness), 0, 300);
      return s;
   }
}

void AppSettings::Load(const char* ini_file)
{
   ConfigurationManager manager;
   manager.OpenFile(ini_file);
   IniReader ini(manager);

   startup_machine = ini.String(kCurrent, "Machine_Settings", startup_machine);
   // Not the LimitSpeed of [Current] : the Qt application and the installed file use full speed
   const std::string limit = ini.String(kSection, "LimitSpeed", std::string(1, limit_speed));
   limit_speed = limit.empty() ? 'G' : limit[0];
   speed = ini.Int(kSection, "Speed", speed);
   reload_disks = ini.Bool(kSection, "ReloadDisks", reload_disks);
   disks[0] = ini.String(kCurrent, "FD1_Path", "");
   disks[1] = ini.String(kCurrent, "FD2_Path", "");

   volume = ini.Int(kSection, "Volume", static_cast<int>(volume * 100.0f + 0.5f)) / 100.0f;
   mute = ini.Bool(kSection, "Mute", mute);
   autoload = ini.Bool(kSection, "Autoload", autoload);
   language = ini.String(kSection, "Language", language);
   screenshot_dir = ini.String(kSection, "ScreenshotDir", screenshot_dir);
   recent_media.clear();
   for (int index = 1; index <= kRecentMedia; index++)
   {
      const std::string path = ini.String(kSection, ("RecentMedia" + std::to_string(index)).c_str(), "");
      if (!path.empty()) recent_media.push_back(path);
   }
   browser_folder = ini.String(kSection, "BrowserFolder", browser_folder);

   scaling = static_cast<Scaling>(SDL_clamp(ini.Int(kSection, "Scaling", scaling), SCALE_FIT, SCALE_STRETCH));
   smooth = ini.Bool(kSection, "Smooth", smooth);
   shader = ReadShader(ini);
   start_full_screen = ini.Bool(kSection, "FullScreen", start_full_screen);
   show_status_bar = ini.Bool(kSection, "StatusBar", show_status_bar);
   show_toolbar = ini.Bool(kSection, "Toolbar", show_toolbar);
   window_x = ini.Int(kSection, "WindowX", window_x);
   window_y = ini.Int(kSection, "WindowY", window_y);
   window_width = ini.Int(kSection, "WindowWidth", window_width);
   window_height = ini.Int(kSection, "WindowHeight", window_height);

   for (int index = 0; index < 2; index++)
   {
      Joystick& joystick = joysticks[index];
      const std::string prefix = "Joystick" + std::to_string(index + 1);
      joystick.source = static_cast<JoystickSource>(SDL_clamp(ini.Int(kSection, (prefix + "Source").c_str(), joystick.source), JOY_NONE, JOY_KEYBOARD));
      joystick.gamepad = ini.String(kSection, (prefix + "Gamepad").c_str(), joystick.gamepad);
      for (int key = 0; key < KEY_COUNT; key++)
      {
         const std::string name = ini.String(kSection, (prefix + kKeyNames[key]).c_str(), "");
         const SDL_Scancode code = name.empty() ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(name.c_str());
         if (code != SDL_SCANCODE_UNKNOWN) joystick.keys[key] = code;
      }
   }
}

bool AppSettings::Save(const char* ini_file) const
{
   // The whole file is read, the keys are changed, and the file is written again
   ConfigurationManager manager;
   manager.OpenFile(ini_file);
   auto set = [&](const char* section, const std::string& key, const std::string& value) {
      manager.SetConfiguration(section, key.c_str(), value.c_str());
   };
   auto set_int = [&](const char* section, const std::string& key, int value) { set(section, key, std::to_string(value)); };

   set(kCurrent, "Machine_Settings", startup_machine);
   set(kSection, "LimitSpeed", std::string(1, limit_speed));
   set_int(kSection, "Speed", speed);
   set_int(kSection, "ReloadDisks", reload_disks);
   set(kCurrent, "FD1_Path", reload_disks ? disks[0] : std::string());
   set(kCurrent, "FD2_Path", reload_disks ? disks[1] : std::string());

   set_int(kSection, "Volume", static_cast<int>(volume * 100.0f + 0.5f));
   set_int(kSection, "Mute", mute);
   set_int(kSection, "Autoload", autoload);
   set(kSection, "Language", language);
   set(kSection, "ScreenshotDir", screenshot_dir);
   for (int index = 1; index <= kRecentMedia; index++)
   {
      set(kSection, "RecentMedia" + std::to_string(index), index <= static_cast<int>(recent_media.size()) ? recent_media[index - 1] : std::string());
   }
   set(kSection, "BrowserFolder", browser_folder);

   set_int(kSection, "Scaling", scaling);
   set_int(kSection, "Smooth", smooth);
   auto set_float = [&](const char* key, float value) {
      char text[32];
      SDL_snprintf(text, sizeof(text), "%g", value);
      set(kSection, key, text);
   };
   set_int(kSection, "ShaderPreset", shader.preset);
   set_int(kSection, "ShaderBeam", shader.beam);
   set_int(kSection, "ScanlineBrightness", shader.scanline_brightness);
   set_float("SpotDark", shader.spot_dark);
   set_float("SpotBright", shader.spot_bright);
   set_float("SpotWidth", shader.spot_width);
   set_float("RedX", shader.red_x);
   set_float("RedY", shader.red_y);
   set_float("BlueX", shader.blue_x);
   set_float("BlueY", shader.blue_y);
   set_int(kSection, "Mask", shader.mask);
   set_int(kSection, "MaskStrength", shader.mask_strength);
   set_float("MaskPitch", shader.mask_pitch);
   set_int(kSection, "Curvature", shader.curvature);
   set_int(kSection, "Corner", shader.corner);
   set_int(kSection, "Vignetting", shader.vignetting);
   set_float("Persistence", shader.persistence);
   set_int(kSection, "Monochrome", shader.monochrome);
   set_float("CrtGamma", shader.crt_gamma);
   set_float("DisplayGamma", shader.display_gamma);
   set_int(kSection, "Brightness", shader.brightness);
   set_int(kSection, "FullScreen", start_full_screen);
   set_int(kSection, "StatusBar", show_status_bar);
   set_int(kSection, "Toolbar", show_toolbar);
   set_int(kSection, "WindowX", window_x);
   set_int(kSection, "WindowY", window_y);
   set_int(kSection, "WindowWidth", window_width);
   set_int(kSection, "WindowHeight", window_height);

   for (int index = 0; index < 2; index++)
   {
      const Joystick& joystick = joysticks[index];
      const std::string prefix = "Joystick" + std::to_string(index + 1);
      set_int(kSection, prefix + "Source", joystick.source);
      set(kSection, prefix + "Gamepad", joystick.gamepad);
      for (int key = 0; key < KEY_COUNT; key++)
      {
         set(kSection, prefix + kKeyNames[key], SDL_GetScancodeName(joystick.keys[key]));
      }
   }

   manager.CloseFile();
   return true;
}

void AppSettings::AddRecentMedia(const std::string& path)
{
   std::error_code error;
   std::filesystem::path absolute = std::filesystem::absolute(std::filesystem::u8path(path), error);
   const std::string full = error ? path : absolute.lexically_normal().u8string();
   recent_media.erase(std::remove(recent_media.begin(), recent_media.end(), full), recent_media.end());
   recent_media.insert(recent_media.begin(), full);
   if (recent_media.size() > kRecentMedia) recent_media.resize(kRecentMedia);
}

std::string AppSettings::GetScreenshotFolder() const
{
   if (!screenshot_dir.empty()) return screenshot_dir;

   const char* pictures = SDL_GetUserFolder(SDL_FOLDER_PICTURES);
   // Without a pictures folder : not ./Sugarbox, the name of the program on Linux and macOS
   if (pictures == nullptr) return (std::filesystem::current_path() / "Screenshots").u8string();
   return (std::filesystem::u8path(pictures) / "Sugarbox").u8string();
}
