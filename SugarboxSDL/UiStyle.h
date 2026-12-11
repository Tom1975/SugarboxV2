#pragma once

#include "imgui.h"

// Look of the interface : the font (Roboto Medium, built into the binary), the colours, and the icons of the
// toolbar, drawn as vector shapes (sharp at any size and DPI, no icon font needed).
namespace UiStyle
{
   // Font and colours. scale : DPI scale of the main window.
   void Apply(float scale);

   // Accent colour (active toggles, selection)
   ImU32 Accent(float alpha = 1.0f);

   enum class Icon
   {
      Open, Power, Pause, Play, Turbo, Disk, Tape, Stop, QuickSave, QuickLoad, Camera, Sound, Mute, FullScreen,
      Settings, Debug, Rewind, Record, Eject, Keyboard,
   };

   // The icon in the square of side 'size' from 'origin'
   void DrawIcon(ImDrawList* draw, Icon icon, ImVec2 origin, float size, ImU32 colour);

   // Button of the toolbar : true when clicked. active : drawn as a toggle that is on. badge : a letter in the
   // lower right corner (drive A, B)
   bool IconButton(const char* id, Icon icon, const char* tooltip, bool enabled = true, bool active = false, const char* badge = nullptr);
   // Vertical separator between groups of buttons
   void ToolbarSeparator();
}
