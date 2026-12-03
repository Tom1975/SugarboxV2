#pragma once

#include <QtWidgets>
#include <QDialog>

#include <string>
#include <vector>

#include "Emulation.h"

// Peripherals : what is plugged into the connectors of the CPC (docs/PERIPHERALS.md). Same view as the SDL window :
// - expansion port : the chain of cards in order (drag to reorder, unplug), the cards to plug (double click or drag
//   onto the chain), the Multiface II STOP button and its paging ;
// - printer port : the device, BUSY ; DMP 2000 : DIP switch, output as text or PDF, new paper ; Digiblaster level ;
// - joystick port : COM1 / COM2, the switches closed.
// A non modal window, refreshed while it is shown. Plugging holds the emulation (Emulation::CommandLock).
class PeripheralsDialog : public QDialog
{
   Q_OBJECT

public:
   explicit PeripheralsDialog(QWidget* parent = nullptr);

   void SetEmulator(Emulation* emulation) { emulation_ = emulation; }

protected:
   void showEvent(QShowEvent* event) override;
   void hideEvent(QHideEvent* event) override;

private:
   void Refresh();
   void RefreshExpansion();
   void RefreshPrinter();
   void RefreshJoystick();
   void RefreshRomBoard();
   void RefreshAux();
   void LoadRomSocket();
   void EmptyRomSocket();

   void SetChain(const std::vector<std::string>& chain);
   void ChainReordered();
   void PlugSelectedCard();
   void UnplugSelectedCard();
   void SetPrinter(int index);
   void SetJoystick(int common, int index);
   void SaveOutput(bool pdf);
   void KeepAsDefault();
   void BackToDefault();

   Motherboard* Board() const { return emulation_->GetEngine()->GetMotherboard(); }

   Emulation* emulation_ = nullptr;
   QTimer refresh_timer_;
   bool refreshing_ = false;

   // Expansion port
   QListWidget* chain_ = nullptr;
   QListWidget* catalog_ = nullptr;
   QLabel* multiface_state_ = nullptr;
   QPushButton* multiface_stop_ = nullptr;
   QGroupBox* rom_board_ = nullptr;
   QTableWidget* sockets_ = nullptr;

   // Printer port
   QComboBox* printer_ = nullptr;
   QLabel* busy_ = nullptr;
   QWidget* dmp_panel_ = nullptr;
   QCheckBox* auto_line_feed_ = nullptr;
   QLabel* printed_ = nullptr;
   QPlainTextEdit* text_ = nullptr;
   QPushButton* save_text_ = nullptr;
   QPushButton* save_pdf_ = nullptr;
   QPushButton* new_paper_ = nullptr;
   QProgressBar* dac_ = nullptr;

   // Joystick port
   QComboBox* joystick_[2] = {};
   QLabel* switches_[2] = {};

   // AUX socket (Plus)
   QGroupBox* aux_group_ = nullptr;
   QComboBox* aux_ = nullptr;

   QLabel* message_ = nullptr;
};
