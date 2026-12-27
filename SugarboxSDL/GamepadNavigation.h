#pragma once

#include <SDL3/SDL.h>

#include "imgui.h"

// The interface driven by the gamepads alone (main thread) :
// - D-pad or left stick : from item to item, A and B as Dear ImGui takes them ;
// - right stick : a pointer, with R2 (or a press on the stick) as left button and L2 as right button, for what is only
//   made for the mouse ;
// - a text edited : a keyboard is drawn over the interface.
// It replaces the gamepads of the SDL backend of Dear ImGui, which knows none of these.
class GamepadNavigation
{
public:
   // Each event of SDL : a button pressed and released between two frames is not lost
   void ProcessEvent(const SDL_Event& event);
   // After the new frame of the SDL backend, before the one of Dear ImGui. active : the gamepads drive the interface
   void NewFrame(bool active);
   // Last in the frame : the keyboard of the text edited
   void Draw();

   // The gamepad types a text : its buttons are the ones of the keyboard drawn
   bool IsTyping() const { return typing_; }

   // -1, 0 or 1 : L1 or R1 was pressed, to change of tab
   static int TabStep();
   // Right was pressed on the item just drawn : from a list to what is beside it, whatever the height of its lines
   static bool GoesRight();

protected:
   struct State
   {
      bool buttons[SDL_GAMEPAD_BUTTON_COUNT] = {};
      float left_x = 0.0f, left_y = 0.0f, right_x = 0.0f, right_y = 0.0f;
      float left_trigger = 0.0f, right_trigger = 0.0f;
   };

   State Read();
   void MovePointer(const State& state, float elapsed);
   void HidePointer();
   void Type(const State& state);

   bool active_ = false;
   State previous_;
   // Buttons pressed since the last frame
   bool pressed_[SDL_GAMEPAD_BUTTON_COUNT] = {};
   // Still held from the game, or from the text typed : nothing until they are released
   bool ignored_[SDL_GAMEPAD_BUTTON_COUNT] = {};
   Uint64 last_frame_ = 0;

   bool pointer_shown_ = false;
   ImVec2 pointer_ = {};

   // Keyboard : the key under the cursor, and the repetition of the D-pad
   bool typing_ = false;
   bool upper_case_ = false;
   int row_ = 1;
   int column_ = 0;
   Uint64 next_move_ = 0;
};
