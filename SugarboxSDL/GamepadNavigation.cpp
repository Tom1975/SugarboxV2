#include "GamepadNavigation.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>

#include "imgui_internal.h"

#include "Translate.h"
#include "UiStyle.h"

namespace
{
   const float kDeadZone = 0.25f;
   // The left stick as a D-pad
   const float kDirection = 0.5f;
   const float kTrigger = 0.4f;

   const int kRows = 5;
   const int kColumns = 10;
   const char kKeys[kRows][kColumns + 1] = { "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._/", "\\:()'&+,!~" };

   float Axis(SDL_Gamepad* gamepad, SDL_GamepadAxis axis)
   {
      return SDL_GetGamepadAxis(gamepad, axis) / 32767.0f;
   }

   // The stick pushed the most, of all the gamepads
   void Keep(float& value, float other)
   {
      if (std::fabs(other) > std::fabs(value)) value = other;
   }
}

int GamepadNavigation::TabStep()
{
   if (ImGui::IsAnyItemActive()) return 0;
   if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false)) return -1;
   if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)) return 1;
   return 0;
}

bool GamepadNavigation::GoesRight()
{
   return ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, false);
}

void GamepadNavigation::ProcessEvent(const SDL_Event& event)
{
   if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT)
   {
      pressed_[event.gbutton.button] = true;
   }
}

GamepadNavigation::State GamepadNavigation::Read()
{
   State state;
   int count = 0;
   SDL_JoystickID* ids = SDL_GetGamepads(&count);
   for (int i = 0; ids != nullptr && i < count; i++)
   {
      // Opened by GamepadInput
      SDL_Gamepad* gamepad = SDL_GetGamepadFromID(ids[i]);
      if (gamepad == nullptr) continue;
      for (int button = 0; button < SDL_GAMEPAD_BUTTON_COUNT; button++)
      {
         if (SDL_GetGamepadButton(gamepad, static_cast<SDL_GamepadButton>(button))) state.buttons[button] = true;
      }
      Keep(state.left_x, Axis(gamepad, SDL_GAMEPAD_AXIS_LEFTX));
      Keep(state.left_y, Axis(gamepad, SDL_GAMEPAD_AXIS_LEFTY));
      Keep(state.right_x, Axis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX));
      Keep(state.right_y, Axis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY));
      Keep(state.left_trigger, Axis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
      Keep(state.right_trigger, Axis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
   }
   SDL_free(ids);

   for (int button = 0; button < SDL_GAMEPAD_BUTTON_COUNT; button++)
   {
      state.buttons[button] = state.buttons[button] || pressed_[button];
      pressed_[button] = false;
   }
   if (state.left_x < -kDirection) state.buttons[SDL_GAMEPAD_BUTTON_DPAD_LEFT] = true;
   if (state.left_x > kDirection) state.buttons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT] = true;
   if (state.left_y < -kDirection) state.buttons[SDL_GAMEPAD_BUTTON_DPAD_UP] = true;
   if (state.left_y > kDirection) state.buttons[SDL_GAMEPAD_BUTTON_DPAD_DOWN] = true;
   return state;
}

void GamepadNavigation::NewFrame(bool active)
{
   ImGuiIO& io = ImGui::GetIO();
   const Uint64 now = SDL_GetTicks();
   const float elapsed = std::min((now - last_frame_) / 1000.0f, 0.1f);
   last_frame_ = now;

   // Always read : the buttons already pressed when the interface opens are known
   const State state = Read();
   if (active) io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
   if (!active && !active_)
   {
      previous_ = state;
      return;
   }
   const bool typing = active && io.WantTextInput;
   if ((active && !active_) || (typing_ && !typing)) std::copy(std::begin(state.buttons), std::end(state.buttons), std::begin(ignored_));
   active_ = active;
   if (typing && !typing_)
   {
      row_ = 1;
      column_ = 0;
      upper_case_ = false;
   }
   typing_ = typing;

   // While a text is typed, the buttons are the ones of the keyboard
   const bool navigate = active && !typing;
   static const struct { ImGuiKey key; SDL_GamepadButton button; } kButtons[] = {
      { ImGuiKey_GamepadStart, SDL_GAMEPAD_BUTTON_START },
      { ImGuiKey_GamepadFaceDown, SDL_GAMEPAD_BUTTON_SOUTH },
      { ImGuiKey_GamepadFaceRight, SDL_GAMEPAD_BUTTON_EAST },
      { ImGuiKey_GamepadFaceLeft, SDL_GAMEPAD_BUTTON_WEST },
      { ImGuiKey_GamepadFaceUp, SDL_GAMEPAD_BUTTON_NORTH },
      { ImGuiKey_GamepadDpadLeft, SDL_GAMEPAD_BUTTON_DPAD_LEFT },
      { ImGuiKey_GamepadDpadRight, SDL_GAMEPAD_BUTTON_DPAD_RIGHT },
      { ImGuiKey_GamepadDpadUp, SDL_GAMEPAD_BUTTON_DPAD_UP },
      { ImGuiKey_GamepadDpadDown, SDL_GAMEPAD_BUTTON_DPAD_DOWN },
      { ImGuiKey_GamepadL1, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER },
      { ImGuiKey_GamepadR1, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER } };
   for (const auto& entry : kButtons)
   {
      ignored_[entry.button] = ignored_[entry.button] && state.buttons[entry.button];
      const bool down = navigate && state.buttons[entry.button] && !ignored_[entry.button];
      io.AddKeyEvent(entry.key, down);
      if (down) HidePointer();
   }

   if (navigate) MovePointer(state, elapsed);
   else HidePointer();
   if (typing) Type(state);
   previous_ = state;
}

void GamepadNavigation::MovePointer(const State& state, float elapsed)
{
   ImGuiIO& io = ImGui::GetIO();
   const float length = std::sqrt(state.right_x * state.right_x + state.right_y * state.right_y);
   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   if (length > kDeadZone)
   {
      if (!pointer_shown_)
      {
         pointer_shown_ = true;
         if (pointer_.x == 0.0f && pointer_.y == 0.0f) pointer_ = viewport->GetCenter();
      }
      // Slow near the centre of the stick ; the height of the screen in a second when it is fully pushed
      const float push = std::min((length - kDeadZone) / (1.0f - kDeadZone), 1.0f);
      const float distance = push * push * viewport->Size.y * elapsed;
      pointer_.x = ImClamp(pointer_.x + state.right_x / length * distance, viewport->Pos.x, viewport->Pos.x + viewport->Size.x - 1.0f);
      pointer_.y = ImClamp(pointer_.y + state.right_y / length * distance, viewport->Pos.y, viewport->Pos.y + viewport->Size.y - 1.0f);
   }
   if (!pointer_shown_) return;
   io.MouseDrawCursor = true;
   io.AddMousePosEvent(pointer_.x, pointer_.y);
   io.AddMouseButtonEvent(ImGuiMouseButton_Left, state.right_trigger > kTrigger || state.buttons[SDL_GAMEPAD_BUTTON_RIGHT_STICK]);
   io.AddMouseButtonEvent(ImGuiMouseButton_Right, state.left_trigger > kTrigger);
}

void GamepadNavigation::HidePointer()
{
   if (!pointer_shown_) return;
   pointer_shown_ = false;
   ImGuiIO& io = ImGui::GetIO();
   io.MouseDrawCursor = false;
   io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
   io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
   io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
}

void GamepadNavigation::Type(const State& state)
{
   ImGuiIO& io = ImGui::GetIO();
   auto pressed = [&](SDL_GamepadButton button) { return state.buttons[button] && !previous_.buttons[button]; };
   auto send = [&](ImGuiKey key) {
      io.AddKeyEvent(key, true);
      io.AddKeyEvent(key, false);
   };

   const int x = (state.buttons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT] ? 1 : 0) - (state.buttons[SDL_GAMEPAD_BUTTON_DPAD_LEFT] ? 1 : 0);
   const int y = (state.buttons[SDL_GAMEPAD_BUTTON_DPAD_DOWN] ? 1 : 0) - (state.buttons[SDL_GAMEPAD_BUTTON_DPAD_UP] ? 1 : 0);
   const bool started = pressed(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || pressed(SDL_GAMEPAD_BUTTON_DPAD_LEFT)
      || pressed(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || pressed(SDL_GAMEPAD_BUTTON_DPAD_UP);
   const Uint64 now = SDL_GetTicks();
   if ((x != 0 || y != 0) && (started || now >= next_move_))
   {
      column_ = (column_ + x + kColumns) % kColumns;
      row_ = (row_ + y + kRows) % kRows;
      next_move_ = now + (started ? 400 : 110);
   }

   if (pressed(SDL_GAMEPAD_BUTTON_SOUTH))
   {
      const char key = kKeys[row_][column_];
      io.AddInputCharacter(static_cast<unsigned int>(upper_case_ ? toupper(static_cast<unsigned char>(key)) : key));
   }
   if (pressed(SDL_GAMEPAD_BUTTON_NORTH)) io.AddInputCharacter(' ');
   if (pressed(SDL_GAMEPAD_BUTTON_WEST)) send(ImGuiKey_Backspace);
   if (pressed(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) send(ImGuiKey_LeftArrow);
   if (pressed(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) send(ImGuiKey_RightArrow);
   if (state.left_trigger > kTrigger && previous_.left_trigger <= kTrigger) upper_case_ = !upper_case_;
   if (pressed(SDL_GAMEPAD_BUTTON_START)) send(ImGuiKey_Enter);
   if (pressed(SDL_GAMEPAD_BUTTON_EAST)) send(ImGuiKey_Escape);
}

void GamepadNavigation::Draw()
{
   if (!typing_) return;
   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   ImDrawList* draw = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
   const float font = ImGui::GetFontSize();
   const float key_size = font * 2.0f;
   const float gap = font * 0.2f;
   const float margin = font * 0.8f;
   const char* help[2] = { Tr("A : type.   X : delete.   Y : space.   L2 : capitals.   L1, R1 : move in the text."),
      Tr("Start : OK.   B : cancel.") };
   const float keys_width = kColumns * key_size + (kColumns - 1) * gap;
   const float width = std::max(keys_width, ImGui::CalcTextSize(help[0]).x) + margin * 2.0f;
   const float height = kRows * (key_size + gap) + 2.0f * font * 1.3f + margin * 2.0f;

   // At the bottom, unless it hides the text edited
   const ImVec2 edited = ImGui::GetCurrentContext()->PlatformImeData.InputPos;
   const float x = viewport->Pos.x + (viewport->Size.x - width) * 0.5f;
   float y = viewport->Pos.y + viewport->Size.y - height - font;
   if (edited.y + font * 1.5f > y) y = viewport->Pos.y + font;

   draw->AddRectFilled(ImVec2(x, y), ImVec2(x + width, y + height), ImGui::GetColorU32(ImGuiCol_PopupBg), font * 0.4f);
   draw->AddRect(ImVec2(x, y), ImVec2(x + width, y + height), UiStyle::Accent(), font * 0.4f);
   for (int row = 0; row < kRows; row++)
   {
      for (int column = 0; column < kColumns; column++)
      {
         const ImVec2 at(x + (width - keys_width) * 0.5f + column * (key_size + gap), y + margin + row * (key_size + gap));
         const bool selected = row == row_ && column == column_;
         draw->AddRectFilled(at, ImVec2(at.x + key_size, at.y + key_size), selected ? UiStyle::Accent() : ImGui::GetColorU32(ImGuiCol_Button), font * 0.2f);
         const char key[2] = { static_cast<char>(upper_case_ ? toupper(static_cast<unsigned char>(kKeys[row][column])) : kKeys[row][column]), 0 };
         const ImVec2 size = ImGui::CalcTextSize(key);
         draw->AddText(ImVec2(at.x + (key_size - size.x) * 0.5f, at.y + (key_size - size.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), key);
      }
   }
   const float text_y = y + margin + kRows * (key_size + gap) + font * 0.2f;
   for (int line = 0; line < 2; line++)
   {
      draw->AddText(ImVec2(x + margin, text_y + line * font * 1.3f), ImGui::GetColorU32(ImGuiCol_TextDisabled), help[line]);
   }
}
