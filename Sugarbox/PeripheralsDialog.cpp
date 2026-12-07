#include "PeripheralsDialog.h"

#include <algorithm>
#include <fstream>

namespace
{
   // Item data : the identifier of the device
   const int kIdRole = Qt::UserRole;

   // Tooltip of a device : its description, its category, and the machines it works with when not this one
   QString Summary(Motherboard* board, const IDevice* device)
   {
      if (device == nullptr) return QString();
      QString text = QString("%1\n(%2)").arg(device->Description(), IDevice::CategoryName(device->GetCategory()));
      if (!board->WorksHere(device))
      {
         QStringList machines;
         for (int type = 0; type < IDevice::kNbMachines; type++)
            if (device->WorksWith(type)) machines << IDevice::MachineName(type);
         text += "\nNot for this machine : " + machines.join(", ");
      }
      return text;
   }

   // File patterns of a declaration ("*.rom;*.bin") as a Qt filter
   QString FileFilter(const char* patterns)
   {
      const QString list = QString(patterns != nullptr ? patterns : "").replace(';', ' ');
      return list.isEmpty() ? QString("All files (*)") : QString("%1;;All files (*)").arg(list);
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

   // Settings of the devices plugged, from their declarations
   settings_group_ = new QGroupBox("Settings of the devices plugged", this);
   QVBoxLayout* settings_layout = new QVBoxLayout(settings_group_);
   QScrollArea* scroll = new QScrollArea();
   scroll->setWidgetResizable(true);
   scroll->setMinimumHeight(120);
   settings_ = new QWidget();
   scroll->setWidget(settings_);
   settings_layout->addWidget(scroll);
   layout->addWidget(settings_group_);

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
   RefreshPrinter();
   RefreshJoystick();
   RefreshAux();
   RefreshSettings();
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
         item->setToolTip(Summary(board, device));
         if (!board->WorksHere(device)) item->setForeground(Qt::darkRed);
      }
      for (IExpansionDevice* device : board->ExpansionCatalog())
      {
         if (std::find(chain.begin(), chain.end(), device->Id()) != chain.end()) continue;
         QListWidgetItem* item = new QListWidgetItem(device->Name(), catalog_);
         item->setData(kIdRole, QString(device->Id()));
         item->setToolTip(Summary(board, device));
         if (!board->WorksHere(device)) item->setForeground(Qt::gray);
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
   emulation_->GetEngine()->StoreDeviceSettings();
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

///////////////////////////////////////////////////
// Settings of the devices plugged

std::vector<IDevice*> PeripheralsDialog::PluggedDevices() const
{
   // Each device once, in the order of the connectors : expansion chain, printer, joysticks, AUX
   Motherboard* board = Board();
   std::vector<IDevice*> devices;
   auto add = [&devices](IDevice* device)
   {
      if (device == nullptr || std::find(devices.begin(), devices.end(), device) != devices.end()) return;
      const IDevice::Setting* settings = nullptr;
      const IDevice::Button* buttons = nullptr;
      if (device->Settings(&settings) > 0 || device->Buttons(&buttons) > 0) devices.push_back(device);
   };
   for (int i = 0; i < board->GetExpansionPort()->NbDevices(); i++)
      add(board->GetExpansionPort()->Device(i));
   add(board->GetPrinterPort()->Device());
   for (int common = 0; common < 2; common++)
      add(board->GetJoystickPort()->Device(common));
   add(board->GetAuxPort()->Device());
   return devices;
}

void PeripheralsDialog::BuildSettings(const std::vector<IDevice*>& devices)
{
   settings_devices_ = devices;
   setting_rows_.clear();
   delete settings_->layout();
   for (QWidget* child : settings_->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
      delete child;

   QGridLayout* grid = new QGridLayout(settings_);
   int row = 0;
   for (IDevice* device : devices)
   {
      QLabel* title = new QLabel(QString("<b>%1</b>").arg(device->Name()));
      grid->addWidget(title, row, 0, 1, 3);
      const std::string id = device->Id();
      // The buttons of the device, on its title row
      const IDevice::Button* device_buttons = nullptr;
      const int nb_buttons = device->Buttons(&device_buttons);
      if (nb_buttons > 0)
      {
         QHBoxLayout* buttons = new QHBoxLayout();
         for (int i = 0; i < nb_buttons; i++)
         {
            const std::string key = device_buttons[i].key;
            QPushButton* button = new QPushButton(device_buttons[i].label);
            button->setToolTip(device_buttons[i].help);
            connect(button, &QPushButton::clicked, this, [this, id, key]() { PressDeviceButton(id, key); });
            buttons->addWidget(button);
         }
         grid->addLayout(buttons, row, 3);
      }
      row++;
      const IDevice::Setting* settings = nullptr;
      const int count = device->Settings(&settings);
      for (int i = 0; i < count; i++)
      {
         const IDevice::Setting& setting = settings[i];
         const std::string key = setting.key;
         QLabel* label = new QLabel(setting.label);
         label->setToolTip(setting.help);
         QLabel* note = new QLabel();
         QWidget* value = nullptr;
         switch (setting.type)
         {
         case IDevice::Setting::Type::Bool:
         {
            QCheckBox* box = new QCheckBox();
            connect(box, &QCheckBox::toggled, this, [this, id, key](bool on) { SetDeviceSetting(id, key, on ? "1" : "0"); });
            value = box;
            break;
         }
         case IDevice::Setting::Type::Integer:
         {
            QSpinBox* spin = new QSpinBox();
            spin->setRange(setting.min, setting.max);
            connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, id, key](int v) { SetDeviceSetting(id, key, std::to_string(v)); });
            value = spin;
            break;
         }
         case IDevice::Setting::Type::Choice:
         {
            QComboBox* combo = new QComboBox();
            combo->addItems(QString(setting.choices != nullptr ? setting.choices : "").split('|', Qt::SkipEmptyParts));
            connect(combo, QOverload<int>::of(&QComboBox::activated), this, [this, id, key, combo](int)
            {
               SetDeviceSetting(id, key, combo->currentText().toStdString());
            });
            value = combo;
            break;
         }
         case IDevice::Setting::Type::File:
         case IDevice::Setting::Type::Folder:
         case IDevice::Setting::Type::Image:
         {
            QLineEdit* line = new QLineEdit();
            line->setReadOnly(true);
            value = line;
            const bool folder = (setting.type == IDevice::Setting::Type::Folder);
            QPushButton* load = new QPushButton(folder ? "Choose..." : "Load...");
            QPushButton* remove = new QPushButton("Remove");
            const QString filter = FileFilter(setting.filter);
            connect(load, &QPushButton::clicked, this, [this, id, key, filter, folder]() { LoadSettingFile(id, key, filter, folder); });
            connect(remove, &QPushButton::clicked, this, [this, id, key]() { SetDeviceSetting(id, key, ""); });
            QHBoxLayout* buttons = new QHBoxLayout();
            buttons->addWidget(load);
            buttons->addWidget(remove);
            grid->addLayout(buttons, row, 3);
            break;
         }
         }
         value->setToolTip(setting.help);
         grid->addWidget(label, row, 0);
         grid->addWidget(value, row, 1);
         grid->addWidget(note, row, 2);
         setting_rows_.push_back({ device, key, setting.type, value, note });
         row++;
      }
   }
   grid->setColumnStretch(1, 1);
   grid->setRowStretch(row, 1);
}

void PeripheralsDialog::RefreshSettings()
{
   const std::vector<IDevice*> devices = PluggedDevices();
   settings_group_->setVisible(!devices.empty());
   if (devices != settings_devices_) BuildSettings(devices);

   for (const SettingRow& row : setting_rows_)
   {
      const QString value = QString::fromStdString(row.device->GetSetting(row.key));
      const QSignalBlocker blocker(row.value);
      switch (row.type)
      {
      case IDevice::Setting::Type::Bool:
         static_cast<QCheckBox*>(row.value)->setChecked(value == "1");
         break;
      case IDevice::Setting::Type::Integer:
         if (!row.value->hasFocus()) static_cast<QSpinBox*>(row.value)->setValue(value.toInt());
         break;
      case IDevice::Setting::Type::Choice:
         static_cast<QComboBox*>(row.value)->setCurrentText(value);
         break;
      case IDevice::Setting::Type::File:
      case IDevice::Setting::Type::Folder:
      case IDevice::Setting::Type::Image:
      {
         QLineEdit* line = static_cast<QLineEdit*>(row.value);
         const QString name = QString::fromStdString(std::filesystem::u8path(value.toStdString()).filename().u8string());
         if (line->text() != name) line->setText(name);
         line->setToolTip(value);
         break;
      }
      }
      const QString note = QString::fromStdString(row.device->SettingNote(row.key));
      if (row.note->text() != note) row.note->setText(note);
   }
}

void PeripheralsDialog::SetDeviceSetting(const std::string& id, const std::string& key, const std::string& value)
{
   if (refreshing_) return;
   bool ok = false;
   {
      const Emulation::CommandLock lock(emulation_);
      ok = emulation_->GetEngine()->SetDeviceSetting(id, key, value);
   }
   message_->setText(ok ? QString() : QString("%1 : %2 not taken").arg(QString::fromStdString(key), QString::fromStdString(value)));
   Refresh();
}

void PeripheralsDialog::PressDeviceButton(const std::string& id, const std::string& key)
{
   const bool ok = emulation_->GetEngine()->PressDeviceButton(id, key);
   message_->setText(ok ? QString() : QString("%1 : not available").arg(QString::fromStdString(key)));
}

void PeripheralsDialog::LoadSettingFile(const std::string& id, const std::string& key, const QString& filter, bool folder)
{
   const QString path = folder ? QFileDialog::getExistingDirectory(this, QString::fromStdString(key))
                               : QFileDialog::getOpenFileName(this, QString::fromStdString(key), QString(), filter);
   if (path.isEmpty()) return;
   SetDeviceSetting(id, key, path.toUtf8().toStdString());
}
