#include "UiStyle.h"

#include <cmath>

#include "Translate.h"
#include "UiFont.h"

namespace
{
   ImVec4 Rgb(int r, int g, int b, float a = 1.0f)
   {
      return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
   }

   // Palette : dark neutral greys, one blue accent
   const ImVec4 kBackground = Rgb(0x1C, 0x1D, 0x22);
   const ImVec4 kPanel = Rgb(0x24, 0x26, 0x2D);
   const ImVec4 kFrame = Rgb(0x2E, 0x31, 0x3A);
   const ImVec4 kFrameHovered = Rgb(0x3A, 0x3E, 0x4A);
   const ImVec4 kFrameActive = Rgb(0x46, 0x4B, 0x5A);
   const ImVec4 kBorder = Rgb(0x38, 0x3B, 0x46);
   const ImVec4 kText = Rgb(0xE4, 0xE6, 0xEB);
   const ImVec4 kTextDisabled = Rgb(0x7C, 0x80, 0x8C);
   const ImVec4 kAccent = Rgb(0x4C, 0x8D, 0xE8);
   const ImVec4 kAccentHovered = Rgb(0x63, 0x9E, 0xF0);
   const ImVec4 kAccentActive = Rgb(0x3B, 0x76, 0xCC);

   // Size of the font, before the DPI scale
   const float kFontSize = 15.0f;
}

void UiStyle::Apply(float scale)
{
   ImGuiIO& io = ImGui::GetIO();
   ImFontConfig config;
   // The data is static : not freed by the atlas
   config.FontDataOwnedByAtlas = false;
   io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(kUiFont), static_cast<int>(kUiFont_size), kFontSize, &config);

   ImGuiStyle& style = ImGui::GetStyle();
   style = ImGuiStyle();
   style.FontSizeBase = kFontSize;
   style.WindowPadding = ImVec2(10.0f, 8.0f);
   style.FramePadding = ImVec2(8.0f, 4.0f);
   style.ItemSpacing = ImVec2(8.0f, 6.0f);
   style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
   style.ScrollbarSize = 12.0f;
   style.GrabMinSize = 10.0f;
   // System windows (debugger beside the screen) look like the others : square windows
   style.WindowRounding = 0.0f;
   style.ChildRounding = 4.0f;
   style.FrameRounding = 4.0f;
   style.PopupRounding = 4.0f;
   style.ScrollbarRounding = 6.0f;
   style.GrabRounding = 4.0f;
   style.TabRounding = 4.0f;
   style.WindowBorderSize = 1.0f;
   style.FrameBorderSize = 0.0f;
   style.PopupBorderSize = 1.0f;
   style.SeparatorTextBorderSize = 2.0f;

   ImVec4* c = style.Colors;
   c[ImGuiCol_Text] = kText;
   c[ImGuiCol_TextDisabled] = kTextDisabled;
   c[ImGuiCol_WindowBg] = kBackground;
   c[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
   c[ImGuiCol_PopupBg] = kPanel;
   c[ImGuiCol_Border] = kBorder;
   c[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
   c[ImGuiCol_FrameBg] = kFrame;
   c[ImGuiCol_FrameBgHovered] = kFrameHovered;
   c[ImGuiCol_FrameBgActive] = kFrameActive;
   c[ImGuiCol_TitleBg] = kPanel;
   c[ImGuiCol_TitleBgActive] = kFrame;
   c[ImGuiCol_TitleBgCollapsed] = kPanel;
   c[ImGuiCol_MenuBarBg] = kPanel;
   c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
   c[ImGuiCol_ScrollbarGrab] = kFrameHovered;
   c[ImGuiCol_ScrollbarGrabHovered] = kFrameActive;
   c[ImGuiCol_ScrollbarGrabActive] = kAccent;
   c[ImGuiCol_CheckMark] = kAccentHovered;
   c[ImGuiCol_SliderGrab] = kAccent;
   c[ImGuiCol_SliderGrabActive] = kAccentHovered;
   c[ImGuiCol_Button] = kFrame;
   c[ImGuiCol_ButtonHovered] = kFrameHovered;
   c[ImGuiCol_ButtonActive] = kAccentActive;
   c[ImGuiCol_Header] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.35f);
   c[ImGuiCol_HeaderHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.55f);
   c[ImGuiCol_HeaderActive] = kAccent;
   c[ImGuiCol_Separator] = kBorder;
   c[ImGuiCol_SeparatorHovered] = kAccentHovered;
   c[ImGuiCol_SeparatorActive] = kAccent;
   c[ImGuiCol_ResizeGrip] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.25f);
   c[ImGuiCol_ResizeGripHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.6f);
   c[ImGuiCol_ResizeGripActive] = kAccent;
   c[ImGuiCol_Tab] = kPanel;
   c[ImGuiCol_TabHovered] = kFrameHovered;
   c[ImGuiCol_TabSelected] = kFrame;
   c[ImGuiCol_TabSelectedOverline] = kAccent;
   c[ImGuiCol_TabDimmed] = kPanel;
   c[ImGuiCol_TabDimmedSelected] = kFrame;
   c[ImGuiCol_TabDimmedSelectedOverline] = kFrameActive;
   c[ImGuiCol_DockingPreview] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.5f);
   c[ImGuiCol_TableHeaderBg] = kFrame;
   c[ImGuiCol_TableBorderStrong] = kBorder;
   c[ImGuiCol_TableBorderLight] = kFrame;
   c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.03f);
   c[ImGuiCol_TextSelectedBg] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.4f);
   c[ImGuiCol_NavCursor] = kAccentHovered;
   c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.5f);

   style.ScaleAllSizes(scale);
   style.FontScaleDpi = scale;
}

ImU32 UiStyle::Accent(float alpha)
{
   return ImGui::ColorConvertFloat4ToU32(ImVec4(kAccent.x, kAccent.y, kAccent.z, alpha));
}

void UiStyle::DrawIcon(ImDrawList* draw, Icon icon, ImVec2 origin, float size, ImU32 colour)
{
   // Coordinates in a square of side 1
   auto p = [&](float x, float y) { return ImVec2(origin.x + x * size, origin.y + y * size); };
   const float line = std::fmax(1.0f, size * 0.085f);
   const float pi = 3.14159265f;

   switch (icon)
   {
   case Icon::Open:
      draw->PathLineTo(p(0.10f, 0.82f));
      draw->PathLineTo(p(0.10f, 0.20f));
      draw->PathLineTo(p(0.38f, 0.20f));
      draw->PathLineTo(p(0.46f, 0.30f));
      draw->PathLineTo(p(0.86f, 0.30f));
      draw->PathLineTo(p(0.86f, 0.42f));
      draw->PathStroke(colour, 0, line);
      draw->AddQuadFilled(p(0.10f, 0.82f), p(0.22f, 0.44f), p(0.94f, 0.44f), p(0.80f, 0.82f), colour);
      break;
   case Icon::Power:
      draw->PathArcTo(p(0.5f, 0.55f), size * 0.32f, -pi * 0.5f + 0.6f, pi * 1.5f - 0.6f, 24);
      draw->PathStroke(colour, 0, line);
      draw->AddLine(p(0.5f, 0.12f), p(0.5f, 0.52f), colour, line);
      break;
   case Icon::Pause:
      draw->AddRectFilled(p(0.26f, 0.20f), p(0.42f, 0.80f), colour, size * 0.03f);
      draw->AddRectFilled(p(0.58f, 0.20f), p(0.74f, 0.80f), colour, size * 0.03f);
      break;
   case Icon::Play:
      draw->AddTriangleFilled(p(0.28f, 0.18f), p(0.28f, 0.82f), p(0.82f, 0.50f), colour);
      break;
   case Icon::Turbo:
      draw->AddTriangleFilled(p(0.12f, 0.22f), p(0.12f, 0.78f), p(0.50f, 0.50f), colour);
      draw->AddTriangleFilled(p(0.50f, 0.22f), p(0.50f, 0.78f), p(0.88f, 0.50f), colour);
      break;
   case Icon::Rewind:
      draw->AddTriangleFilled(p(0.88f, 0.22f), p(0.88f, 0.78f), p(0.50f, 0.50f), colour);
      draw->AddTriangleFilled(p(0.50f, 0.22f), p(0.50f, 0.78f), p(0.12f, 0.50f), colour);
      break;
   case Icon::Record:
      draw->AddCircleFilled(p(0.5f, 0.5f), size * 0.28f, IM_COL32(0xE0, 0x40, 0x40, (colour >> IM_COL32_A_SHIFT) & 0xFF), 20);
      break;
   case Icon::Eject:
      draw->AddTriangleFilled(p(0.5f, 0.16f), p(0.84f, 0.56f), p(0.16f, 0.56f), colour);
      draw->AddRectFilled(p(0.16f, 0.68f), p(0.84f, 0.82f), colour);
      break;
   case Icon::Keyboard:
   {
      draw->AddRect(p(0.04f, 0.24f), p(0.96f, 0.80f), colour, size * 0.06f, 0, line);
      for (int row = 0; row < 2; row++)
      {
         for (int column = 0; column < 5; column++)
         {
            const float x = 0.16f + column * 0.15f, y = 0.36f + row * 0.14f;
            draw->AddRectFilled(p(x, y), p(x + 0.09f, y + 0.08f), colour);
         }
      }
      draw->AddRectFilled(p(0.28f, 0.64f), p(0.72f, 0.71f), colour);
      break;
   }
   case Icon::Disk:
      // 3 inch disk : the case, its shutter and its label
      draw->PathLineTo(p(0.14f, 0.12f));
      draw->PathLineTo(p(0.74f, 0.12f));
      draw->PathLineTo(p(0.86f, 0.24f));
      draw->PathLineTo(p(0.86f, 0.88f));
      draw->PathLineTo(p(0.14f, 0.88f));
      draw->PathStroke(colour, ImDrawFlags_Closed, line);
      draw->AddRectFilled(p(0.30f, 0.12f), p(0.64f, 0.36f), colour);
      draw->AddRect(p(0.26f, 0.54f), p(0.74f, 0.88f), colour, 0.0f, 0, line);
      break;
   case Icon::Tape:
      draw->AddRect(p(0.06f, 0.22f), p(0.94f, 0.80f), colour, size * 0.06f, 0, line);
      draw->AddCircle(p(0.32f, 0.46f), size * 0.09f, colour, 12, line);
      draw->AddCircle(p(0.68f, 0.46f), size * 0.09f, colour, 12, line);
      draw->PathLineTo(p(0.24f, 0.80f));
      draw->PathLineTo(p(0.30f, 0.66f));
      draw->PathLineTo(p(0.70f, 0.66f));
      draw->PathLineTo(p(0.76f, 0.80f));
      draw->PathStroke(colour, 0, line);
      break;
   case Icon::Stop:
      draw->AddRectFilled(p(0.24f, 0.24f), p(0.76f, 0.76f), colour, size * 0.04f);
      break;
   case Icon::QuickSave:
   case Icon::QuickLoad:
   {
      // An arrow into the tray (save) or out of it (load)
      const bool save = icon == Icon::QuickSave;
      draw->PathLineTo(p(0.14f, 0.58f));
      draw->PathLineTo(p(0.14f, 0.86f));
      draw->PathLineTo(p(0.86f, 0.86f));
      draw->PathLineTo(p(0.86f, 0.58f));
      draw->PathStroke(colour, 0, line);
      if (save)
      {
         draw->AddLine(p(0.5f, 0.10f), p(0.5f, 0.50f), colour, line);
         draw->AddTriangleFilled(p(0.30f, 0.44f), p(0.70f, 0.44f), p(0.50f, 0.70f), colour);
      }
      else
      {
         draw->AddLine(p(0.5f, 0.38f), p(0.5f, 0.74f), colour, line);
         draw->AddTriangleFilled(p(0.30f, 0.38f), p(0.70f, 0.38f), p(0.50f, 0.10f), colour);
      }
      break;
   }
   case Icon::Camera:
      draw->AddRect(p(0.08f, 0.30f), p(0.92f, 0.84f), colour, size * 0.08f, 0, line);
      draw->AddRectFilled(p(0.34f, 0.18f), p(0.62f, 0.30f), colour, size * 0.03f);
      draw->AddCircle(p(0.5f, 0.57f), size * 0.16f, colour, 16, line);
      break;
   case Icon::Sound:
   case Icon::Mute:
   {
      const ImVec2 speaker[] = { p(0.10f, 0.38f), p(0.28f, 0.38f), p(0.50f, 0.18f), p(0.50f, 0.82f), p(0.28f, 0.62f), p(0.10f, 0.62f) };
      draw->AddConvexPolyFilled(speaker, 6, colour);
      if (icon == Icon::Sound)
      {
         draw->PathArcTo(p(0.52f, 0.5f), size * 0.18f, -0.8f, 0.8f, 8);
         draw->PathStroke(colour, 0, line);
         draw->PathArcTo(p(0.52f, 0.5f), size * 0.34f, -0.8f, 0.8f, 12);
         draw->PathStroke(colour, 0, line);
      }
      else
      {
         draw->AddLine(p(0.62f, 0.36f), p(0.90f, 0.64f), colour, line);
         draw->AddLine(p(0.62f, 0.64f), p(0.90f, 0.36f), colour, line);
      }
      break;
   }
   case Icon::FullScreen:
   {
      const float a = 0.14f, b = 0.38f, e = 0.86f, f = 0.62f;
      draw->AddLine(p(a, b), p(a, a), colour, line);
      draw->AddLine(p(a, a), p(b, a), colour, line);
      draw->AddLine(p(f, a), p(e, a), colour, line);
      draw->AddLine(p(e, a), p(e, b), colour, line);
      draw->AddLine(p(e, f), p(e, e), colour, line);
      draw->AddLine(p(e, e), p(f, e), colour, line);
      draw->AddLine(p(b, e), p(a, e), colour, line);
      draw->AddLine(p(a, e), p(a, f), colour, line);
      break;
   }
   case Icon::Settings:
   {
      // Gear : 8 teeth around a ring
      const ImVec2 centre = p(0.5f, 0.5f);
      for (int tooth = 0; tooth < 8; tooth++)
      {
         const float angle = tooth * pi / 4.0f;
         const ImVec2 dir(std::cos(angle), std::sin(angle));
         draw->AddLine(ImVec2(centre.x + dir.x * size * 0.26f, centre.y + dir.y * size * 0.26f),
            ImVec2(centre.x + dir.x * size * 0.42f, centre.y + dir.y * size * 0.42f), colour, line * 1.6f);
      }
      draw->AddCircle(centre, size * 0.26f, colour, 20, line * 1.4f);
      draw->AddCircleFilled(centre, size * 0.08f, colour);
      break;
   }
   case Icon::Debug:
   {
      // Bug : body, head, legs, antennas
      draw->AddCircleFilled(p(0.5f, 0.60f), size * 0.22f, colour, 20);
      draw->AddCircleFilled(p(0.5f, 0.30f), size * 0.11f, colour, 12);
      for (int side = -1; side <= 1; side += 2)
      {
         for (int leg = 0; leg < 3; leg++)
         {
            const float y = 0.48f + leg * 0.14f;
            draw->AddLine(p(0.5f + side * 0.20f, y), p(0.5f + side * 0.40f, y - 0.06f + leg * 0.06f), colour, line);
         }
         draw->AddLine(p(0.5f + side * 0.06f, 0.22f), p(0.5f + side * 0.18f, 0.08f), colour, line);
      }
      break;
   }
   }
}

bool UiStyle::IconButton(const char* id, Icon icon, const char* tooltip, bool enabled, bool active, const char* badge)
{
   const float size = ImGui::GetFrameHeight();
   const ImVec2 origin = ImGui::GetCursorScreenPos();
   ImGui::BeginDisabled(!enabled);
   const bool clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
   const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
   const bool held = ImGui::IsItemActive();
   ImGui::EndDisabled();

   ImDrawList* draw = ImGui::GetWindowDrawList();
   const ImGuiStyle& style = ImGui::GetStyle();
   const ImVec2 corner(origin.x + size, origin.y + size);
   if (active) draw->AddRectFilled(origin, corner, Accent(held ? 0.9f : (hovered ? 0.7f : 0.5f)), style.FrameRounding);
   else if (enabled && (held || hovered)) draw->AddRectFilled(origin, corner, ImGui::GetColorU32(held ? ImGuiCol_FrameBgActive : ImGuiCol_FrameBgHovered), style.FrameRounding);
   const ImU32 colour = ImGui::GetColorU32(enabled ? ImGuiCol_Text : ImGuiCol_TextDisabled);
   const float margin = size * 0.18f;
   DrawIcon(draw, icon, ImVec2(origin.x + margin, origin.y + margin), size - margin * 2.0f, colour);
   if (badge != nullptr)
   {
      // On a disc of the bar colour, so that it reads over the icon
      const float font_size = ImGui::GetFontSize() * 0.62f;
      const ImVec2 text = ImGui::GetFont()->CalcTextSizeA(font_size, FLT_MAX, 0.0f, badge);
      const ImVec2 centre(corner.x - margin * 0.9f, corner.y - margin * 0.9f);
      draw->AddCircleFilled(centre, font_size * 0.62f, ImGui::GetColorU32(ImGuiCol_MenuBarBg));
      draw->AddText(ImGui::GetFont(), font_size, ImVec2(centre.x - text.x * 0.5f, centre.y - text.y * 0.5f), colour, badge);
   }
   if (hovered && tooltip != nullptr) ImGui::SetTooltip("%s", Tr(tooltip));
   return clicked && enabled;
}

void UiStyle::ToolbarSeparator()
{
   const float height = ImGui::GetFrameHeight();
   const ImVec2 at = ImGui::GetCursorScreenPos();
   const float x = at.x + ImGui::GetStyle().ItemSpacing.x * 0.5f;
   ImGui::GetWindowDrawList()->AddLine(ImVec2(x, at.y + height * 0.2f), ImVec2(x, at.y + height * 0.8f), ImGui::GetColorU32(ImGuiCol_Separator), 1.0f);
   ImGui::Dummy(ImVec2(ImGui::GetStyle().ItemSpacing.x, height));
}
