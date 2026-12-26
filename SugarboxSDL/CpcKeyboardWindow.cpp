#include "CpcKeyboardWindow.h"

#include <cmath>
#include <string>

#include "imgui.h"

#include "Emulation.h"
#include "Translate.h"
#include "UiStyle.h"

namespace
{
   enum KeyKind { KEY_CHARACTER, KEY_CONTROL, KEY_FUNCTION, KEY_MODIFIER };

   // A key : its place (in key widths), its labels and its place in the matrix (line, bit). Labels : the
   // character typed with SHIFT above, the other one below (one label : in the middle).
   struct Key
   {
      float x, y, width;
      const char* label;
      const char* shifted;
      unsigned char line, bit;
      KeyKind kind;
   };

   // CPC 6128, English layout : the main block, then the block of the function keys and the cursor keys.
   // The RETURN key is two rectangles of the same key.
   const Key kKeys[] = {
      // Row 0
      { 0.0f, 0, 1.0f, "ESC", nullptr, 8, 2, KEY_CONTROL },
      { 1.0f, 0, 1.0f, "1", "!", 8, 0, KEY_CHARACTER },
      { 2.0f, 0, 1.0f, "2", "\"", 8, 1, KEY_CHARACTER },
      { 3.0f, 0, 1.0f, "3", "#", 7, 1, KEY_CHARACTER },
      { 4.0f, 0, 1.0f, "4", "$", 7, 0, KEY_CHARACTER },
      { 5.0f, 0, 1.0f, "5", "%", 6, 1, KEY_CHARACTER },
      { 6.0f, 0, 1.0f, "6", "&", 6, 0, KEY_CHARACTER },
      { 7.0f, 0, 1.0f, "7", "'", 5, 1, KEY_CHARACTER },
      { 8.0f, 0, 1.0f, "8", "(", 5, 0, KEY_CHARACTER },
      { 9.0f, 0, 1.0f, "9", ")", 4, 1, KEY_CHARACTER },
      { 10.0f, 0, 1.0f, "0", "_", 4, 0, KEY_CHARACTER },
      { 11.0f, 0, 1.0f, "-", "=", 3, 1, KEY_CHARACTER },
      { 12.0f, 0, 1.0f, "^", "\xC2\xA3", 3, 0, KEY_CHARACTER },
      { 13.0f, 0, 1.0f, "CLR", nullptr, 2, 0, KEY_CONTROL },
      { 14.0f, 0, 1.0f, "DEL", nullptr, 9, 7, KEY_CONTROL },
      // Row 1
      { 0.0f, 1, 1.5f, "TAB", nullptr, 8, 4, KEY_CONTROL },
      { 1.5f, 1, 1.0f, "Q", nullptr, 8, 3, KEY_CHARACTER },
      { 2.5f, 1, 1.0f, "W", nullptr, 7, 3, KEY_CHARACTER },
      { 3.5f, 1, 1.0f, "E", nullptr, 7, 2, KEY_CHARACTER },
      { 4.5f, 1, 1.0f, "R", nullptr, 6, 2, KEY_CHARACTER },
      { 5.5f, 1, 1.0f, "T", nullptr, 6, 3, KEY_CHARACTER },
      { 6.5f, 1, 1.0f, "Y", nullptr, 5, 3, KEY_CHARACTER },
      { 7.5f, 1, 1.0f, "U", nullptr, 5, 2, KEY_CHARACTER },
      { 8.5f, 1, 1.0f, "I", nullptr, 4, 3, KEY_CHARACTER },
      { 9.5f, 1, 1.0f, "O", nullptr, 4, 2, KEY_CHARACTER },
      { 10.5f, 1, 1.0f, "P", nullptr, 3, 3, KEY_CHARACTER },
      { 11.5f, 1, 1.0f, "@", "|", 3, 2, KEY_CHARACTER },
      { 12.5f, 1, 1.0f, "[", "{", 2, 1, KEY_CHARACTER },
      { 13.5f, 1, 1.5f, "RETURN", nullptr, 2, 2, KEY_CONTROL },
      // Row 2
      { 0.0f, 2, 1.75f, "CAPS", nullptr, 8, 6, KEY_CONTROL },
      { 1.75f, 2, 1.0f, "A", nullptr, 8, 5, KEY_CHARACTER },
      { 2.75f, 2, 1.0f, "S", nullptr, 7, 4, KEY_CHARACTER },
      { 3.75f, 2, 1.0f, "D", nullptr, 7, 5, KEY_CHARACTER },
      { 4.75f, 2, 1.0f, "F", nullptr, 6, 5, KEY_CHARACTER },
      { 5.75f, 2, 1.0f, "G", nullptr, 6, 4, KEY_CHARACTER },
      { 6.75f, 2, 1.0f, "H", nullptr, 5, 4, KEY_CHARACTER },
      { 7.75f, 2, 1.0f, "J", nullptr, 5, 5, KEY_CHARACTER },
      { 8.75f, 2, 1.0f, "K", nullptr, 4, 5, KEY_CHARACTER },
      { 9.75f, 2, 1.0f, "L", nullptr, 4, 4, KEY_CHARACTER },
      { 10.75f, 2, 1.0f, ":", "*", 3, 5, KEY_CHARACTER },
      { 11.75f, 2, 1.0f, ";", "+", 3, 4, KEY_CHARACTER },
      { 12.75f, 2, 1.0f, "]", "}", 2, 3, KEY_CHARACTER },
      { 13.75f, 2, 1.25f, "", nullptr, 2, 2, KEY_CONTROL },
      // Row 3
      { 0.0f, 3, 2.25f, "SHIFT", nullptr, 2, 5, KEY_MODIFIER },
      { 2.25f, 3, 1.0f, "Z", nullptr, 8, 7, KEY_CHARACTER },
      { 3.25f, 3, 1.0f, "X", nullptr, 7, 7, KEY_CHARACTER },
      { 4.25f, 3, 1.0f, "C", nullptr, 7, 6, KEY_CHARACTER },
      { 5.25f, 3, 1.0f, "V", nullptr, 6, 7, KEY_CHARACTER },
      { 6.25f, 3, 1.0f, "B", nullptr, 6, 6, KEY_CHARACTER },
      { 7.25f, 3, 1.0f, "N", nullptr, 5, 6, KEY_CHARACTER },
      { 8.25f, 3, 1.0f, "M", nullptr, 4, 6, KEY_CHARACTER },
      { 9.25f, 3, 1.0f, ",", "<", 4, 7, KEY_CHARACTER },
      { 10.25f, 3, 1.0f, ".", ">", 3, 7, KEY_CHARACTER },
      { 11.25f, 3, 1.0f, "/", "?", 3, 6, KEY_CHARACTER },
      { 12.25f, 3, 1.0f, "\\", "`", 2, 6, KEY_CHARACTER },
      { 13.25f, 3, 1.75f, "SHIFT", nullptr, 2, 5, KEY_MODIFIER },
      // Row 4
      { 0.0f, 4, 2.0f, "CONTROL", nullptr, 2, 7, KEY_MODIFIER },
      { 2.0f, 4, 1.5f, "COPY", nullptr, 1, 1, KEY_CONTROL },
      { 3.5f, 4, 9.0f, "", nullptr, 5, 7, KEY_CHARACTER },
      { 12.5f, 4, 2.5f, "ENTER", nullptr, 0, 6, KEY_CONTROL },
      // Function keys and cursor keys
      { 15.5f, 0, 1.0f, "f7", nullptr, 1, 2, KEY_FUNCTION },
      { 16.5f, 0, 1.0f, "f8", nullptr, 1, 3, KEY_FUNCTION },
      { 17.5f, 0, 1.0f, "f9", nullptr, 0, 3, KEY_FUNCTION },
      { 15.5f, 1, 1.0f, "f4", nullptr, 2, 4, KEY_FUNCTION },
      { 16.5f, 1, 1.0f, "f5", nullptr, 1, 4, KEY_FUNCTION },
      { 17.5f, 1, 1.0f, "f6", nullptr, 0, 4, KEY_FUNCTION },
      { 15.5f, 2, 1.0f, "f1", nullptr, 1, 5, KEY_FUNCTION },
      { 16.5f, 2, 1.0f, "f2", nullptr, 1, 6, KEY_FUNCTION },
      { 17.5f, 2, 1.0f, "f3", nullptr, 0, 5, KEY_FUNCTION },
      { 15.5f, 3, 1.0f, "f0", nullptr, 1, 7, KEY_FUNCTION },
      { 16.5f, 3, 1.0f, "UP", nullptr, 0, 0, KEY_CONTROL },
      { 17.5f, 3, 1.0f, "f.", nullptr, 0, 7, KEY_FUNCTION },
      { 15.5f, 4, 1.0f, "LEFT", nullptr, 1, 0, KEY_CONTROL },
      { 16.5f, 4, 1.0f, "DOWN", nullptr, 0, 2, KEY_CONTROL },
      { 17.5f, 4, 1.0f, "RIGHT", nullptr, 0, 1, KEY_CONTROL },
   };
   const int kNbKeys = static_cast<int>(sizeof(kKeys) / sizeof(kKeys[0]));

   // A character of the keyboard maps (ISO 8859-1) in UTF-8 ; empty when none
   std::string Utf8(char c)
   {
      const unsigned char code = static_cast<unsigned char>(c);
      if (code < 0x21 || code == 0x7F) return std::string();
      if (code < 0x80) return std::string(1, static_cast<char>(code));
      // 0xFF : -1, the value of no character in the files of the maps
      if (code < 0xA0 || code == 0xFF) return std::string();
      std::string text;
      text += static_cast<char>(0xC0 | (code >> 6));
      text += static_cast<char>(0x80 | (code & 0x3F));
      return text;
   }
   const float kWidthInKeys = 18.5f;
   const float kRows = 5.0f;
}

void CpcKeyboardWindow::Send(const bool wanted[10][8])
{
   EmulatorEngine* engine = emulation_->GetEngine();
   if (engine == nullptr) return;
   for (unsigned int line = 0; line < 10; line++)
   {
      for (unsigned int bit = 0; bit < 8; bit++)
      {
         if (wanted[line][bit] != sent_[line][bit])
         {
            engine->GetKeyboardHandler()->KeyAction(line, bit, wanted[line][bit]);
            sent_[line][bit] = wanted[line][bit];
         }
      }
   }
}

void CpcKeyboardWindow::ReleaseAll()
{
   const bool none[10][8] = {};
   for (auto& latched : latched_) latched = false;
   Send(none);
}

void CpcKeyboardWindow::Draw(bool gamepad)
{
   static_assert(sizeof(kKeys) / sizeof(kKeys[0]) <= sizeof(latched_) / sizeof(latched_[0]), "latched_ too small");
   if (!open_)
   {
      ReleaseAll();
      return;
   }

   const float font = ImGui::GetFontSize();
   ImGui::SetNextWindowSize(ImVec2(font * 2.4f * kWidthInKeys + font * 1.5f, font * 2.4f * kRows + font * 4.5f), ImGuiCond_FirstUseEver);
   ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar;
   if (gamepad)
   {
      const ImGuiViewport* viewport = ImGui::GetMainViewport();
      const float width = viewport->Size.x * 0.9f;
      const float height = std::fmin(viewport->Size.y * 0.6f, width / kWidthInKeys * kRows + font * 5.0f);
      ImGui::SetNextWindowSize(ImVec2(width, height));
      ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y - font * 0.5f),
         ImGuiCond_Always, ImVec2(0.5f, 1.0f));
   }
   else
   {
      flags |= ImGuiWindowFlags_NoFocusOnAppearing;
   }
   const std::string title = std::string(Tr("CPC keyboard")) + "###cpckeyboard";
   if (!ImGui::Begin(title.c_str(), &open_, flags))
   {
      // Folded : nothing stays pressed
      ReleaseAll();
      ImGui::End();
      return;
   }
   ImGui::PushTextWrapPos(0.0f);
   if (gamepad) ImGui::TextDisabled("%s", Tr("A : press the key. SHIFT, CONTROL : until the next key. B : back to the menu. Back : back to the game."));
   else ImGui::TextDisabled("%s", Tr("Click : the key is held while the button is. SHIFT, CONTROL : until the next key. Right click : held until the next right click."));
   ImGui::PopTextWrapPos();

   // The size of a key follows the width of the window
   const ImVec2 region = ImGui::GetContentRegionAvail();
   const float unit = std::fmax(font * 1.4f, std::fmin(region.x / kWidthInKeys, region.y / kRows));
   const float gap = std::fmax(2.0f, unit * 0.07f);
   const ImVec2 origin = ImGui::GetCursorScreenPos();
   ImDrawList* draw = ImGui::GetWindowDrawList();

   KeyboardHandler* handler = emulation_->GetEngine()->GetKeyboardHandler();
   bool wanted[10][8] = {};
   bool character_released = false;
   for (int index = 0; index < kNbKeys; index++)
   {
      const Key& key = kKeys[index];
      const ImVec2 min(origin.x + key.x * unit, origin.y + key.y * unit);
      const ImVec2 size(key.width * unit - gap, unit - gap);
      ImGui::SetCursorScreenPos(min);
      ImGui::PushID(index);
      ImGui::InvisibleButton("##key", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_EnableNav);
      // RETURN is chosen first (the part of the key that has the label)
      if (gamepad && key.line == 2 && key.bit == 2 && key.label[0] != 0) ImGui::SetItemDefaultFocus();
      const bool pad_down = gamepad && ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown);
      const bool held = ImGui::IsItemActive() && (ImGui::IsMouseDown(ImGuiMouseButton_Left) || pad_down);
      const bool hovered = ImGui::IsItemHovered();
      if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) latched_[index] = !latched_[index];
      else if (key.kind == KEY_MODIFIER && (ImGui::IsItemClicked(ImGuiMouseButton_Left) || (pad_down && ImGui::IsItemActivated()))) latched_[index] = !latched_[index];
      if (key.kind != KEY_MODIFIER && ImGui::IsItemDeactivated()) character_released = true;
      ImGui::PopID();

      const bool down = held || latched_[index];
      if (down) wanted[key.line][key.bit] = true;

      // The key : the CPC 6128 has grey keys, the function keys in blue, the others darker
      ImU32 colour;
      switch (key.kind)
      {
      case KEY_FUNCTION: colour = IM_COL32(0x3A, 0x55, 0x80, 0xFF); break;
      case KEY_CHARACTER: colour = IM_COL32(0x4A, 0x4C, 0x55, 0xFF); break;
      default: colour = IM_COL32(0x33, 0x35, 0x3D, 0xFF); break;
      }
      if (key.line == 2 && key.bit == 2) colour = IM_COL32(0x3A, 0x55, 0x80, 0xFF);
      if (down) colour = UiStyle::Accent(latched_[index] && !held ? 0.75f : 1.0f);
      else if (hovered) colour = IM_COL32(0x5C, 0x60, 0x6C, 0xFF);
      const ImVec2 max(min.x + size.x, min.y + size.y);
      const float rounding = unit * 0.08f;
      draw->AddRectFilled(min, max, colour, rounding);
      draw->AddRect(min, max, IM_COL32(0x10, 0x10, 0x14, 0xFF), rounding);

      const ImU32 text = IM_COL32(0xF0, 0xF0, 0xF0, 0xFF);
      // The characters of the key : the ones of the keyboard map of the machine (AZERTY, QWERTY...) when it has
      // some, else the ones of the English 6128
      std::string label = key.label;
      std::string shifted = key.shifted != nullptr ? key.shifted : "";
      if (key.kind == KEY_CHARACTER && label[0] != 0 && handler != nullptr)
      {
         const KeyboardHandler::Key map = handler->GetKey(key.line, key.bit);
         const std::string plain = Utf8(map.c), upper = Utf8(map.c_upper);
         if (!plain.empty() || !upper.empty())
         {
            // A letter : its capital only
            const unsigned char c = static_cast<unsigned char>(map.c);
            if (c >= 'a' && c <= 'z' && static_cast<unsigned char>(map.c_upper) == c - 'a' + 'A')
            {
               label = upper;
               shifted.clear();
            }
            else
            {
               label = plain;
               shifted = upper;
            }
         }
      }
      const float text_size = label.size() > 2 ? std::fmin(font, unit * 0.3f) : std::fmin(font * 1.15f, unit * 0.42f);
      ImFont* font_used = ImGui::GetFont();
      // Cursor keys : an arrow
      const ImVec2 centre((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
      const float arrow = unit * 0.2f;
      if (label == "UP") draw->AddTriangleFilled(ImVec2(centre.x, centre.y - arrow), ImVec2(centre.x - arrow, centre.y + arrow * 0.7f), ImVec2(centre.x + arrow, centre.y + arrow * 0.7f), text);
      else if (label == "DOWN") draw->AddTriangleFilled(ImVec2(centre.x, centre.y + arrow), ImVec2(centre.x + arrow, centre.y - arrow * 0.7f), ImVec2(centre.x - arrow, centre.y - arrow * 0.7f), text);
      else if (label == "LEFT") draw->AddTriangleFilled(ImVec2(centre.x - arrow, centre.y), ImVec2(centre.x + arrow * 0.7f, centre.y + arrow), ImVec2(centre.x + arrow * 0.7f, centre.y - arrow), text);
      else if (label == "RIGHT") draw->AddTriangleFilled(ImVec2(centre.x + arrow, centre.y), ImVec2(centre.x - arrow * 0.7f, centre.y - arrow), ImVec2(centre.x - arrow * 0.7f, centre.y + arrow), text);
      else if (!shifted.empty())
      {
         draw->AddText(font_used, text_size, ImVec2(min.x + unit * 0.14f, min.y + unit * 0.06f), text, shifted.c_str());
         draw->AddText(font_used, text_size, ImVec2(min.x + unit * 0.14f, max.y - text_size - unit * 0.08f), text, label.c_str());
      }
      else if (!label.empty())
      {
         const ImVec2 measure = font_used->CalcTextSizeA(text_size, FLT_MAX, 0.0f, label.c_str());
         draw->AddText(font_used, text_size, ImVec2((min.x + max.x - measure.x) * 0.5f, (min.y + max.y - measure.y) * 0.5f), text, label.c_str());
      }
   }
   // Reserve the place of the keyboard in the window
   ImGui::SetCursorScreenPos(origin);
   ImGui::Dummy(ImVec2(kWidthInKeys * unit, kRows * unit));

   // SHIFT and CONTROL held by a click : released with the next key
   if (character_released)
   {
      for (int index = 0; index < kNbKeys; index++)
      {
         if (kKeys[index].kind == KEY_MODIFIER) latched_[index] = false;
      }
   }
   Send(wanted);
   ImGui::End();
}
