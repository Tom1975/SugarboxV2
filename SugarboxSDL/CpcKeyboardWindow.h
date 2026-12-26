#pragma once

class Emulation;

// The keyboard of the CPC 6128 drawn in a window : a click presses a key of the matrix (line, bit) while
// the button is held. SHIFT and CONTROL stay pressed after a click, until the next key is released ;
// a right click holds any key until the next right click.
class CpcKeyboardWindow
{
public:
   void Init(Emulation* emulation) { emulation_ = emulation; }
   void Open() { open_ = true; }
   void Close() { open_ = false; }
   bool IsOpen() const { return open_; }
   // gamepad : the keys are chosen with the D-pad and pressed with A ; the window is at the bottom of the screen
   void Draw(bool gamepad = false);

protected:
   // Pressed keys of the matrix, as sent
   void Send(const bool wanted[10][8]);
   void ReleaseAll();

   Emulation* emulation_ = nullptr;
   bool open_ = false;
   bool sent_[10][8] = {};
   // Held by a click (SHIFT, CONTROL) or by a right click : index of the key in the layout
   bool latched_[96] = {};
};
