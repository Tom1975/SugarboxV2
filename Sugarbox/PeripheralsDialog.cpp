#include "PeripheralsDialog.h"

#include <algorithm>
#include <fstream>

namespace
{
   // Item data : the identifier of the device
   const int kIdRole = Qt::UserRole;

   QString Summary(const std::string& id)
   {
      if (id == "playcity") return "2 x YMZ294, Z84C30 CTC (#F880-#F98x)";
      if (id == "multiface2") return "8 KB ROM, 8 KB RAM, STOP button";
      if (id == "rom_board") return "16 sockets of upper ROMs, selected by #DFxx (ROMDIS)";
      if (id == "lightpen") return "LPEN -> CRTC R16 / R17 ; click on the CPC screen to press the pen (hold to draw)";
      if (id == "magnum_phaser") return "Light gun : LPEN -> CRTC R16 / R17 while the trigger (click) is held";
      return QString();
   }

   // Drop of a card of the catalogue on the chain : plugged there
   class ChainList : public QListWidget
   {
   public:
      std::function<void(const std::string&, int)> on_card_dropped;
      std::function<void()> on_reordered;

   protected:
      void dropEvent(QDropEvent* event) override
      {
         QListWidget* source = qobject_cast<QListWidget*>(event->source());
         if (source != nullptr && source != this && source->currentItem() != nullptr)
         {
            const std::string id = source->currentItem()->data(kIdRole).toString().toStdString();
            const QModelIndex index = indexAt(event->position().toPoint());
            event->setDropAction(Qt::IgnoreAction);
            event->accept();
            if (on_card_dropped) on_card_dropped(id, index.isValid() ? index.row() : count());
            return;
         }
         QListWidget::dropEvent(event);
         if (on_reordered) on_reordered();
      }
   };
}

PeripheralsDialog::PeripheralsDialog(QWidget* parent) : QDialog(parent)
{
   setWindowTitle("Peripherals");
   setModal(false);
   QVBoxLayout* layout = new QVBoxLayout(this);

   // Expansion port
   QGroupBox* expansion = new QGroupBox("Expansion port", this);
   QGridLayout* expansion_layout = new QGridLayout(expansion);
   ChainList* chain = new ChainList();
   chain_ = chain;
   chain_->setDragDropMode(QAbstractItemView::DragDrop);
   chain_->setDefaultDropAction(Qt::MoveAction);
   chain_->setToolTip("The cards from the CPC, in order : drag to reorder, drop a card here to plug it (no reset needed)");
   chain->on_card_dropped = [this](const std::string& id, int row)
   {
      std::vector<std::string> ids = Board()->GetExpansionChain();
      if (std::find(ids.begin(), ids.end(), id) != ids.end()) return;
      ids.insert(ids.begin() + std::min<size_t>(row, ids.size()), id);
      SetChain(ids);
   };
   chain->on_reordered = [this]() { ChainReordered(); };
   catalog_ = new QListWidget();
   catalog_->setDragEnabled(true);
   catalog_->setToolTip("Double click, or drag onto the chain, to plug a card");
   connect(catalog_, &QListWidget::itemDoubleClicked, this, [this]() { PlugSelectedCard(); });
   QPushButton* plug = new QPushButton("< Plug");
   QPushButton* unplug = new QPushButton("Unplug >");
   connect(plug, &QPushButton::clicked, this, [this]() { PlugSelectedCard(); });
   connect(unplug, &QPushButton::clicked, this, [this]() { UnplugSelectedCard(); });
   QVBoxLayout* buttons = new QVBoxLayout();
   buttons->addStretch();
   buttons->addWidget(plug);
   buttons->addWidget(unplug);
   buttons->addStretch();
   expansion_layout->addWidget(new QLabel("Plugged (from the CPC)"), 0, 0);
   expansion_layout->addWidget(new QLabel("Cards"), 0, 2);
   expansion_layout->addWidget(chain_, 1, 0);
   expansion_layout->addLayout(buttons, 1, 1);
   expansion_layout->addWidget(catalog_, 1, 2);
   multiface_state_ = new QLabel();
   multiface_stop_ = new QPushButton("Multiface II STOP");
   connect(multiface_stop_, &QPushButton::clicked, this, [this]() { emulation_->GetEngine()->MultifaceStop(); });
   QHBoxLayout* multiface = new QHBoxLayout();
   multiface->addWidget(multiface_stop_);
   multiface->addWidget(multiface_state_);
   multiface->addStretch();
   expansion_layout->addLayout(multiface, 2, 0, 1, 3);
   layout->addWidget(expansion);

   // ROM board sockets
   rom_board_ = new QGroupBox("ROM board sockets", this);
   QVBoxLayout* rom_layout = new QVBoxLayout(rom_board_);
   rom_layout->addWidget(new QLabel("A filled socket takes the place of the ROM of the CPC with that number (reset to run its init)."));
   sockets_ = new QTableWidget(RomBoard::kNbSockets, 3);
   sockets_->setHorizontalHeaderLabels({ "#", "ROM", "File" });
   sockets_->verticalHeader()->setVisible(false);
   sockets_->setSelectionBehavior(QAbstractItemView::SelectRows);
   sockets_->setSelectionMode(QAbstractItemView::SingleSelection);
   sockets_->setEditTriggers(QAbstractItemView::NoEditTriggers);
   sockets_->horizontalHeader()->setStretchLastSection(true);
   connect(sockets_, &QTableWidget::cellDoubleClicked, this, [this]() { LoadRomSocket(); });
   rom_layout->addWidget(sockets_);
   QHBoxLayout* rom_buttons = new QHBoxLayout();
   QPushButton* load_rom = new QPushButton("Load...");
   QPushButton* empty_rom = new QPushButton("Empty");
   connect(load_rom, &QPushButton::clicked, this, [this]() { LoadRomSocket(); });
   connect(empty_rom, &QPushButton::clicked, this, [this]() { EmptyRomSocket(); });
   rom_buttons->addWidget(load_rom);
   rom_buttons->addWidget(empty_rom);
   rom_buttons->addStretch();
   rom_layout->addLayout(rom_buttons);
   layout->addWidget(rom_board_);

   // Printer port
   QGroupBox* printer = new QGroupBox("Printer port", this);
   QVBoxLayout* printer_layout = new QVBoxLayout(printer);
   QHBoxLayout* device = new QHBoxLayout();
   printer_ = new QComboBox();
   connect(printer_, QOverload<int>::of(&QComboBox::activated), this, [this](int index) { SetPrinter(index); });
   busy_ = new QLabel();
   device->addWidget(new QLabel("Device"));
   device->addWidget(printer_, 1);
   device->addWidget(busy_);
   printer_layout->addLayout(device);

   dmp_panel_ = new QWidget();
   QVBoxLayout* dmp = new QVBoxLayout(dmp_panel_);
   dmp->setContentsMargins(0, 0, 0, 0);
   auto_line_feed_ = new QCheckBox("Line feed after each carriage return (DIP switch)");
   connect(auto_line_feed_, &QCheckBox::toggled, this, [this](bool on)
   {
      if (refreshing_) return;
      const Emulation::CommandLock lock(emulation_);
      Board()->GetDmp2000()->SetAutoLineFeed(on);
   });
   printed_ = new QLabel();
   text_ = new QPlainTextEdit();
   text_->setReadOnly(true);
   text_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
   save_text_ = new QPushButton("Save as text...");
   save_pdf_ = new QPushButton("Save as PDF...");
   new_paper_ = new QPushButton("New paper");
   connect(save_text_, &QPushButton::clicked, this, [this]() { SaveOutput(false); });
   connect(save_pdf_, &QPushButton::clicked, this, [this]() { SaveOutput(true); });
   connect(new_paper_, &QPushButton::clicked, this, [this]()
   {
      const Emulation::CommandLock lock(emulation_);
      Board()->GetDmp2000()->Clear();
   });
   QHBoxLayout* output = new QHBoxLayout();
   output->addWidget(save_text_);
   output->addWidget(save_pdf_);
   output->addWidget(new_paper_);
   output->addStretch();
   dmp->addWidget(auto_line_feed_);
   dmp->addWidget(printed_);
   dmp->addLayout(output);
   dmp->addWidget(text_);
   printer_layout->addWidget(dmp_panel_);
   dac_ = new QProgressBar();
   dac_->setRange(0, 255);
   dac_->setFormat("DAC #%v");
   printer_layout->addWidget(dac_);
   layout->addWidget(printer);

   // Joystick port
   QGroupBox* joystick = new QGroupBox("Joystick port", this);
   QGridLayout* joystick_layout = new QGridLayout(joystick);
   static const char* kCommons[2] = { "COM1 (row 9)", "COM2 (row 6, through the first)" };
   for (int common = 0; common < 2; common++)
   {
      joystick_[common] = new QComboBox();
      switches_[common] = new QLabel();
      connect(joystick_[common], QOverload<int>::of(&QComboBox::activated), this, [this, common](int index)
      {
         SetJoystick(common, index);
      });
      joystick_layout->addWidget(new QLabel(kCommons[common]), common, 0);
      joystick_layout->addWidget(joystick_[common], common, 1);
      joystick_layout->addWidget(switches_[common], common, 2);
   }
   joystick_layout->addWidget(new QLabel("AMX Mouse : click on the CPC screen to hand the mouse over, Ctrl+Alt to take it back."), 2, 0, 1, 3);
   // AUX socket (CPC Plus / GX4000)
   aux_group_ = new QGroupBox("AUX socket (Plus)", this);
   QHBoxLayout* aux_layout = new QHBoxLayout(aux_group_);
   aux_ = new QComboBox();
   connect(aux_, QOverload<int>::of(&QComboBox::activated), this, [this](int index)
   {
      const std::string id = aux_->itemData(index).toString().toStdString();
      {
         const Emulation::CommandLock lock(emulation_);
         Board()->SetAuxDevice(id);
      }
      message_->clear();
      Refresh();
   });
   aux_layout->addWidget(aux_, 1);
   aux_layout->addWidget(new QLabel("Trojan Light Phazer : aim with the pointer, click to shoot"));
   joystick_[1]->setToolTip("As on the real CPC, the second joystick types the keys 6, 5, R, T, G, F, B and V");
   layout->addWidget(joystick);
   layout->addWidget(aux_group_);

   // Default of the machine
   QHBoxLayout* defaults = new QHBoxLayout();
   QPushButton* keep = new QPushButton("Keep as the default of this machine");
   QPushButton* back = new QPushButton("Back to the default");
   connect(keep, &QPushButton::clicked, this, [this]() { KeepAsDefault(); });
   connect(back, &QPushButton::clicked, this, [this]() { BackToDefault(); });
   defaults->addWidget(keep);
   defaults->addWidget(back);
   defaults->addStretch();
   layout->addLayout(defaults);
   message_ = new QLabel();
   layout->addWidget(message_);

   refresh_timer_.setInterval(100);
   connect(&refresh_timer_, &QTimer::timeout, this, [this]() { Refresh(); });
}

void PeripheralsDialog::showEvent(QShowEvent* event)
{
   QDialog::showEvent(event);
   Refresh();
   refresh_timer_.start();
}

void PeripheralsDialog::hideEvent(QHideEvent* event)
{
   refresh_timer_.stop();
   QDialog::hideEvent(event);
}

void PeripheralsDialog::Refresh()
{
   if (emulation_ == nullptr) return;
   refreshing_ = true;
   RefreshExpansion();
   RefreshRomBoard();
   RefreshPrinter();
   RefreshJoystick();
   RefreshAux();
   refreshing_ = false;
}

///////////////////////////////////////////////////
// Expansion port

void PeripheralsDialog::RefreshExpansion()
{
   Motherboard* board = Board();
   const std::vector<std::string> chain = board->GetExpansionChain();

   // Rebuilt only when the chain changed : a selection or a drag in progress stays
   std::vector<std::string> shown;
   for (int i = 0; i < chain_->count(); i++)
      shown.push_back(chain_->item(i)->data(kIdRole).toString().toStdString());
   if (shown != chain || catalog_->count() + chain_->count() != static_cast<int>(board->ExpansionCatalog().size()))
   {
      chain_->clear();
      catalog_->clear();
      for (const std::string& id : chain)
      {
         IExpansionDevice* device = board->FindExpansionDevice(id);
         QListWidgetItem* item = new QListWidgetItem(device != nullptr ? device->Name() : id.c_str(), chain_);
         item->setData(kIdRole, QString::fromStdString(id));
         item->setToolTip(Summary(id));
      }
      for (IExpansionDevice* device : board->ExpansionCatalog())
      {
         if (std::find(chain.begin(), chain.end(), device->Id()) != chain.end()) continue;
         QListWidgetItem* item = new QListWidgetItem(device->Name(), catalog_);
         item->setData(kIdRole, QString(device->Id()));
         item->setToolTip(Summary(device->Id()));
      }
   }

   const bool multiface = board->GetExpansionPort()->IsPlugged(board->GetMultiface());
   multiface_stop_->setEnabled(multiface);
   multiface_state_->setText(!multiface ? "" : board->GetMultiface()->IsPagedIn() ? "<font color='red'>&#9679; paged in</font>"
                                                                                : "<font color='gray'>&#9679; waiting</font>");
}

void PeripheralsDialog::ChainReordered()
{
   std::vector<std::string> ids;
   for (int i = 0; i < chain_->count(); i++)
      ids.push_back(chain_->item(i)->data(kIdRole).toString().toStdString());
   SetChain(ids);
}

void PeripheralsDialog::PlugSelectedCard()
{
   QListWidgetItem* item = catalog_->currentItem();
   if (item == nullptr) return;
   std::vector<std::string> ids = Board()->GetExpansionChain();
   ids.push_back(item->data(kIdRole).toString().toStdString());
   SetChain(ids);
}

void PeripheralsDialog::UnplugSelectedCard()
{
   QListWidgetItem* item = chain_->currentItem();
   if (item == nullptr) return;
   std::vector<std::string> ids = Board()->GetExpansionChain();
   const std::string id = item->data(kIdRole).toString().toStdString();
   ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
   SetChain(ids);
}

void PeripheralsDialog::SetChain(const std::vector<std::string>& chain)
{
   {
      const Emulation::CommandLock lock(emulation_);
      Board()->SetExpansionChain(chain);
   }
   message_->clear();
   // The lists are rebuilt from the machine
   chain_->clear();
   Refresh();
}

///////////////////////////////////////////////////
// ROM board

void PeripheralsDialog::RefreshRomBoard()
{
   RomBoard* roms = Board()->GetRomBoard();
   const bool plugged = Board()->GetExpansionPort()->IsPlugged(roms);
   rom_board_->setVisible(plugged);
   if (!plugged) return;
   for (int socket = 0; socket < RomBoard::kNbSockets; socket++)
   {
      const QString number = QString::number(socket) + (roms->Latch() == socket ? " *" : "");
      const QString name = roms->IsFilled(socket) ? QString::fromStdString(roms->RomName(socket).empty() ? "(no name)" : roms->RomName(socket)) : "empty";
      const QString file = QString::fromStdString(std::filesystem::u8path(roms->Source(socket)).filename().u8string());
      const QString texts[3] = { number, name, file };
      for (int column = 0; column < 3; column++)
      {
         QTableWidgetItem* item = sockets_->item(socket, column);
         if (item == nullptr)
         {
            item = new QTableWidgetItem();
            sockets_->setItem(socket, column, item);
         }
         if (item->text() != texts[column]) item->setText(texts[column]);
      }
      sockets_->item(socket, 2)->setToolTip(QString::fromStdString(roms->Source(socket)));
   }
}

void PeripheralsDialog::LoadRomSocket()
{
   const int socket = sockets_->currentRow();
   if (socket < 0) return;
   const QString path = QFileDialog::getOpenFileName(this, QString("ROM for the socket %1").arg(socket), QString(), "ROM (*.rom *.bin);;All files (*)");
   if (path.isEmpty()) return;
   bool loaded = false;
   {
      const Emulation::CommandLock lock(emulation_);
      loaded = emulation_->GetEngine()->LoadRomBoardSocket(socket, path.toUtf8().toStdString());
   }
   message_->setText(loaded ? QString() : "Could not read " + path);
   Refresh();
}

void PeripheralsDialog::EmptyRomSocket()
{
   const int socket = sockets_->currentRow();
   if (socket < 0) return;
   {
      const Emulation::CommandLock lock(emulation_);
      emulation_->GetEngine()->LoadRomBoardSocket(socket, "");
   }
   Refresh();
}

///////////////////////////////////////////////////
// Printer port

void PeripheralsDialog::RefreshPrinter()
{
   Motherboard* board = Board();
   const std::vector<IPrinterDevice*> catalog = board->PrinterCatalog();
   if (printer_->count() != static_cast<int>(catalog.size()) + 1)
   {
      printer_->clear();
      printer_->addItem("Nothing plugged", QString());
      for (IPrinterDevice* device : catalog)
         printer_->addItem(device->Name(), QString(device->Id()));
   }
   IPrinterDevice* plugged = board->GetPrinterPort()->Device();
   printer_->setCurrentIndex(std::max(0, printer_->findData(QString(plugged != nullptr ? plugged->Id() : ""))));
   busy_->setText(board->GetPrinterPort()->Busy() ? "<font color='red'>&#9679; BUSY</font>" : "<font color='gray'>&#9679; BUSY</font>");

   Dmp2000* dmp = board->GetDmp2000();
   dmp_panel_->setVisible(plugged == dmp);
   if (plugged == dmp)
   {
      auto_line_feed_->setChecked(dmp->AutoLineFeed());
      const std::string text = dmp->Text();
      size_t pages = 0;
      for (const auto& page : dmp->Pages())
         if (!page.glyphs.empty() || !page.dots.empty()) ++pages;
      printed_->setText(QString("Printed : %1 page(s), %2 character(s) of text").arg(pages).arg(text.size()));
      const QString content = QString::fromStdString(text);
      if (text_->toPlainText() != content)
      {
         text_->setPlainText(content);
         text_->moveCursor(QTextCursor::End);
      }
      const bool output = dmp->HasOutput();
      save_text_->setEnabled(output);
      save_pdf_->setEnabled(output);
      new_paper_->setEnabled(output);
   }
   dac_->setVisible(plugged == board->GetDigiblaster());
   if (plugged == board->GetDigiblaster())
      dac_->setValue(board->GetDigiblaster()->Dac());
}

void PeripheralsDialog::SetPrinter(int index)
{
   const std::string id = printer_->itemData(index).toString().toStdString();
   {
      const Emulation::CommandLock lock(emulation_);
      Board()->SetPrinterDevice(id);
   }
   message_->clear();
   Refresh();
}

void PeripheralsDialog::SaveOutput(bool pdf)
{
   const QString path = QFileDialog::getSaveFileName(this, pdf ? "Save the printed pages" : "Save the printed text",
                                                     QString(), pdf ? "PDF (*.pdf)" : "Text (*.txt)");
   if (path.isEmpty()) return;
   std::string content;
   {
      const Emulation::CommandLock lock(emulation_);
      content = pdf ? Board()->GetDmp2000()->Pdf() : Board()->GetDmp2000()->Text();
   }
   std::ofstream file(std::filesystem::u8path(path.toUtf8().toStdString()), std::ios::binary);
   file.write(content.data(), static_cast<std::streamsize>(content.size()));
   message_->setText(file ? "Saved : " + path : "Could not write " + path);
}

///////////////////////////////////////////////////
// Joystick port

void PeripheralsDialog::RefreshJoystick()
{
   static const char* kSwitches[7] = { "Up", "Down", "Left", "Right", "F4", "F5", "F6" };
   for (int common = 0; common < 2; common++)
   {
      const std::vector<IJoystickDevice*> catalog = Board()->JoystickCatalog(common);
      if (joystick_[common]->count() != static_cast<int>(catalog.size()) + 1)
      {
         joystick_[common]->clear();
         joystick_[common]->addItem("Nothing plugged", QString());
         for (IJoystickDevice* device : catalog)
            joystick_[common]->addItem(device->Name(), QString(device->Id()));
      }
      IJoystickDevice* device = Board()->GetJoystickPort()->Device(common);
      joystick_[common]->setCurrentIndex(std::max(0, joystick_[common]->findData(QString(device != nullptr ? device->Id() : ""))));
      QString text;
      if (device != nullptr)
      {
         const unsigned char switches = device->Switches();
         for (int bit = 0; bit < 7; bit++)
         {
            text += QString("<font color='%1'>&#9679;</font>%2 ").arg((switches >> bit) & 1 ? "lime" : "gray").arg(kSwitches[bit]);
         }
      }
      switches_[common]->setText(text);
   }
}

void PeripheralsDialog::RefreshAux()
{
   aux_group_->setEnabled(emulation_->GetEngine()->IsPLUS());
   const std::vector<IAuxDevice*> catalog = Board()->AuxCatalog();
   if (aux_->count() != static_cast<int>(catalog.size()) + 1)
   {
      aux_->clear();
      aux_->addItem("Nothing plugged", QString());
      for (IAuxDevice* device : catalog)
         aux_->addItem(device->Name(), QString(device->Id()));
   }
   aux_->setCurrentIndex(std::max(0, aux_->findData(QString::fromStdString(Board()->GetAuxDeviceId()))));
}

void PeripheralsDialog::SetJoystick(int common, int index)
{
   const std::string id = joystick_[common]->itemData(index).toString().toStdString();
   {
      const Emulation::CommandLock lock(emulation_);
      Board()->SetJoystickDevice(common, id);
   }
   message_->clear();
   Refresh();
}

///////////////////////////////////////////////////
// Default of the machine

void PeripheralsDialog::KeepAsDefault()
{
   MachineSettings* settings = emulation_->GetEngine()->GetSettings();
   if (settings == nullptr) return;
   Motherboard* board = Board();
   settings->SetExpansionChain(board->GetExpansionChain());
   settings->SetPrinterDevice(board->GetPrinterDeviceId());
   settings->SetJoystickDevice(0, board->GetJoystickDeviceId(0));
   settings->SetJoystickDevice(1, board->GetJoystickDeviceId(1));
   settings->SetAuxDevice(board->GetAuxDeviceId());
   settings->SetDmp2000AutoLineFeed(board->GetDmp2000()->AutoLineFeed());
   for (int socket = 0; socket < RomBoard::kNbSockets; socket++)
      settings->SetRomBoardSocket(socket, board->GetRomBoard()->Source(socket));
   message_->setText(settings->Save() ? "Saved in the machine settings." : "The machine settings could not be saved.");
}

void PeripheralsDialog::BackToDefault()
{
   if (emulation_->GetEngine()->GetSettings() == nullptr) return;
   {
      const Emulation::CommandLock lock(emulation_);
      emulation_->GetEngine()->ApplyPeripherals();
   }
   message_->clear();
   chain_->clear();
   Refresh();
}
