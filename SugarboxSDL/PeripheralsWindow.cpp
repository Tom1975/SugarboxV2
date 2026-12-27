#include "PeripheralsWindow.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "imgui.h"

#include "Dialogs.h"
#include "Translate.h"

#include "Emulation.h"

namespace
{
   const char* kCardPayload = "SUGARBOX_CARD";
   const ImVec4 kLedOn(0.35f, 0.9f, 0.35f, 1.0f);
   const ImVec4 kLedRed(0.95f, 0.3f, 0.25f, 1.0f);
   const ImVec4 kLedOff(0.35f, 0.35f, 0.35f, 1.0f);
   const ImVec4 kCardColor(0.20f, 0.27f, 0.36f, 1.0f);

   const SDL_DialogFileFilter kTextFilters[] = { { "Text", "txt" }, { "All files", "*" } };
   const SDL_DialogFileFilter kPdfFilters[] = { { "PDF", "pdf" }, { "All files", "*" } };

   // A system window of its own, even over the main one
   void SeparateWindow()
   {
      ImGuiWindowClass window_class;
      window_class.ViewportFlagsOverrideSet = ImGuiViewportFlags_NoAutoMerge;
      ImGui::SetNextWindowClass(&window_class);
   }

   // A round LED, then its label
   void Led(const char* label, bool on, const ImVec4& color = kLedOn)
   {
      const float size = ImGui::GetTextLineHeight();
      const ImVec2 position = ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(position.x + size * 0.5f, position.y + size * 0.5f), size * 0.32f,
                                                  ImGui::GetColorU32(on ? color : kLedOff));
      ImGui::Dummy(ImVec2(size, size));
      ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
      ImGui::TextUnformatted(Tr(label));
   }

   // What the device says about itself, and the machines it works with when not this one
   std::string Summary(Motherboard* board, const IDevice* device)
   {
      std::string text = std::string(device->Description()) + "\n(" + IDevice::CategoryName(device->GetCategory()) + ")";
      if (!board->WorksHere(device))
      {
         text += std::string("\n") + Tr("Not for this machine :");
         for (int type = 0; type < IDevice::kNbMachines; type++)
            if (device->WorksWith(type)) text += std::string(" ") + IDevice::MachineName(type);
      }
      return text;
   }
}

void PeripheralsWindow::Init(Dialogs* dialogs, Emulation* emulation)
{
   dialogs_ = dialogs;
   emulation_ = emulation;
}

void PeripheralsWindow::DrawMenu()
{
   if (ImGui::MenuItem(Tr("Peripherals..."), nullptr, open_)) open_ = !open_;

   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   const bool multiface = board->GetExpansionPort()->IsPlugged(board->GetMultiface());
   if (ImGui::MenuItem(Tr("Multiface II STOP"), nullptr, false, multiface))
      emulation_->GetEngine()->PressDeviceButton("multiface2", "Stop");
}

void PeripheralsWindow::DrawStatus()
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   if (board->GetExpansionPort()->IsPlugged(board->GetMultiface()))
   {
      ImGui::SameLine(0.0f, ImGui::GetFontSize());
      Led("MF2", board->GetMultiface()->IsPagedIn(), kLedRed);
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Multiface II : red while it is paged in"));
   }
   if (board->GetPrinterPort()->Device() == board->GetDmp2000())
   {
      ImGui::SameLine(0.0f, ImGui::GetFontSize());
      Led("PRN", board->GetDmp2000()->HasOutput());
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("DMP 2000 : green when something is printed (Machine > Peripherals)"));
   }
}

void PeripheralsWindow::Draw(bool gamepad)
{
   has_focus_ = false;
   HandleDialogResults();
   if (!open_) return;

   const float font = ImGui::GetFontSize();
   const ImVec2 origin = ImGui::GetMainViewport()->WorkPos;
   ImGui::SetNextWindowPos(ImVec2(origin.x + font * 4.0f, origin.y + font * 3.0f), ImGuiCond_FirstUseEver);
   ImGui::SetNextWindowSize(ImVec2(font * 40.0f, font * 40.0f), ImGuiCond_FirstUseEver);
   if (gamepad)
   {
      const ImGuiViewport* viewport = ImGui::GetMainViewport();
      ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
      ImGui::SetNextWindowSize(ImVec2(viewport->Size.x * 0.94f, viewport->Size.y * 0.94f));
      ImGui::SetNextWindowViewport(viewport->ID);
   }
   else SeparateWindow();
   const std::string title = std::string(Tr("Peripherals")) + "###peripherals";
   if (!ImGui::Begin(title.c_str(), &open_, ImGuiWindowFlags_NoCollapse))
   {
      ImGui::End();
      return;
   }
   has_focus_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

   MachineSettings* settings = emulation_->GetEngine()->GetSettings();
   if (settings != nullptr) ImGui::TextDisabled("%s", settings->GetDescription());

   DrawExpansion();
   DrawPrinter();
   DrawJoystick();
   DrawAux();
   DrawSettings();
   DrawDefaults();

   if (!message_.empty())
   {
      ImGui::Separator();
      ImGui::TextWrapped("%s", message_.c_str());
   }
   ImGui::End();
}

///////////////////////////////////////////////////
// Expansion connector

void PeripheralsWindow::DrawExpansion()
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   ImGui::SeparatorText(Tr("Expansion port"));
   const float font = ImGui::GetFontSize();
   const std::vector<std::string> chain = board->GetExpansionChain();

   // The chain, from the CPC : each card passes the bus to the next one
   ImGui::BeginChild("##chain", ImVec2(0.0f, font * 7.5f), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_HorizontalScrollbar);
   if (chain.empty())
   {
      ImGui::TextDisabled("%s", Tr("No card. Drag one here from the list below, or click it."));
   }
   std::vector<std::string> new_chain = chain;
   bool changed = false;
   for (size_t i = 0; i < chain.size(); i++)
   {
      IExpansionDevice* device = board->FindExpansionDevice(chain[i]);
      if (device == nullptr) continue;
      if (i > 0) ImGui::SameLine();
      ImGui::PushID(static_cast<int>(i));
      ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardColor);
      ImGui::BeginChild("##card", ImVec2(font * 13.0f, font * 6.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
      ImGui::TextUnformatted(device->Name());
      ImGui::TextWrapped("%s", device->Description());
      if (!board->WorksHere(device)) ImGui::TextColored(kLedRed, "%s", Tr("Not for this machine"));
      if (device == board->GetMultiface())
      {
         // Its STOP button is with the settings of the device
         Led(board->GetMultiface()->IsPagedIn() ? "Paged in" : "Waiting", board->GetMultiface()->IsPagedIn(), kLedRed);
      }
      if (i > 0)
      {
         if (ImGui::SmallButton("<"))
         {
            std::swap(new_chain[i - 1], new_chain[i]);
            changed = true;
         }
         ImGui::SameLine();
      }
      if (i + 1 < chain.size())
      {
         if (ImGui::SmallButton(">"))
         {
            std::swap(new_chain[i], new_chain[i + 1]);
            changed = true;
         }
         ImGui::SameLine();
      }
      if (ImGui::SmallButton(Tr("Unplug")))
      {
         new_chain.erase(std::find(new_chain.begin(), new_chain.end(), chain[i]));
         changed = true;
      }
      ImGui::EndChild();
      ImGui::PopStyleColor();
      ImGui::PopID();
   }
   ImGui::EndChild();

   // A card dropped on the chain : plugged at its end
   if (ImGui::BeginDragDropTarget())
   {
      if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kCardPayload))
      {
         const std::string id(static_cast<const char*>(payload->Data), payload->DataSize);
         if (std::find(new_chain.begin(), new_chain.end(), id) == new_chain.end())
         {
            new_chain.push_back(id);
            changed = true;
         }
      }
      ImGui::EndDragDropTarget();
   }

   // The cards not plugged
   ImGui::TextDisabled("%s", Tr("Cards :"));
   for (IExpansionDevice* device : board->ExpansionCatalog())
   {
      const std::string id = device->Id();
      if (std::find(chain.begin(), chain.end(), id) != chain.end()) continue;
      // On the next line when there is no room left
      ImGui::SameLine();
      if (ImGui::GetContentRegionAvail().x < ImGui::CalcTextSize(device->Name()).x + ImGui::GetStyle().FramePadding.x * 2.0f) ImGui::NewLine();
      ImGui::PushID(id.c_str());
      if (!board->WorksHere(device)) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
      const bool clicked = ImGui::Button(device->Name());
      if (!board->WorksHere(device)) ImGui::PopStyleColor();
      if (clicked)
      {
         new_chain.push_back(id);
         changed = true;
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("%s\nClick or drag to plug it (no reset needed)"), Summary(board, device).c_str());
      if (ImGui::BeginDragDropSource())
      {
         ImGui::SetDragDropPayload(kCardPayload, id.data(), id.size());
         ImGui::TextUnformatted(device->Name());
         ImGui::EndDragDropSource();
      }
      ImGui::PopID();
   }

   if (changed) SetChain(new_chain);
}

///////////////////////////////////////////////////
// Printer connector

void PeripheralsWindow::DrawPrinter()
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   ImGui::SeparatorText(Tr("Printer port"));

   IPrinterDevice* plugged = board->GetPrinterPort()->Device();
   ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.0f);
   if (ImGui::BeginCombo(Tr("Device"), plugged != nullptr ? plugged->Name() : "Nothing plugged"))
   {
      if (ImGui::Selectable(Tr("Nothing plugged"), plugged == nullptr)) SetPrinter("");
      for (IPrinterDevice* device : board->PrinterCatalog())
      {
         if (ImGui::Selectable(device->Name(), device == plugged)) SetPrinter(device->Id());
      }
      ImGui::EndCombo();
   }
   ImGui::SameLine();
   Led("BUSY", board->GetPrinterPort()->Busy(), kLedRed);

   if (plugged == board->GetDmp2000())
   {
      Dmp2000* dmp = board->GetDmp2000();
      const std::string text = dmp->Text();
      size_t pages = 0;
      for (const auto& page : dmp->Pages())
         if (!page.glyphs.empty() || !page.dots.empty()) ++pages;
      ImGui::Text(Tr("Printed : %zu page(s), %zu character(s) of text"), pages, text.size());
      const bool output = dmp->HasOutput();
      ImGui::BeginDisabled(!output);
      if (ImGui::Button(Tr("Save as text..."))) SaveOutput(Output::Text);
      ImGui::SameLine();
      if (ImGui::Button(Tr("Save as PDF..."))) SaveOutput(Output::Pdf);
      ImGui::SameLine();
      if (ImGui::Button(Tr("New paper")))
      {
         const Emulation::CommandLock lock(emulation_);
         dmp->Clear();
      }
      ImGui::EndDisabled();
      if (output)
      {
         ImGui::BeginChild("##printed", ImVec2(0.0f, ImGui::GetFontSize() * 6.0f), ImGuiChildFlags_Borders);
         ImGui::TextUnformatted(text.c_str(), text.c_str() + text.size());
         if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
         ImGui::EndChild();
      }
   }
   else if (plugged == board->GetDigiblaster())
   {
      const unsigned char dac = board->GetDigiblaster()->Dac();
      char label[16];
      std::snprintf(label, sizeof(label), "DAC #%02X", dac);
      ImGui::ProgressBar(dac / 255.0f, ImVec2(ImGui::GetFontSize() * 18.0f, 0.0f), label);
   }
}

///////////////////////////////////////////////////
// Joystick connector

void PeripheralsWindow::DrawJoystick()
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   ImGui::SeparatorText(Tr("Joystick port"));
   static const char* kCommons[2] = { "COM1 (row 9)", "COM2 (row 6, through the first)" };
   static const char* kSwitches[7] = { "Up", "Down", "Left", "Right", "Fire bit 4", "Fire bit 5", "Fire bit 6" };
   for (int common = 0; common < 2; common++)
   {
      ImGui::PushID(common);
      IJoystickDevice* device = board->GetJoystickPort()->Device(common);
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
      if (ImGui::BeginCombo(Tr(kCommons[common]), device != nullptr ? device->Name() : Tr("Nothing plugged")))
      {
         if (ImGui::Selectable(Tr("Nothing plugged"), device == nullptr)) SetJoystick(common, "");
         for (IJoystickDevice* candidate : board->JoystickCatalog(common))
         {
            if (ImGui::Selectable(candidate->Name(), candidate == device)) SetJoystick(common, candidate->Id());
         }
         ImGui::EndCombo();
      }
      if (common == 1 && ImGui::IsItemHovered())
         ImGui::SetTooltip("%s", Tr("As on the real CPC, the second joystick types the keys 6, 5, R, T, G, F, B and V"));
      if (device != nullptr)
      {
         const unsigned char switches = device->Switches();
         for (int bit = 0; bit < 7; bit++)
         {
            ImGui::SameLine();
            Led(kSwitches[bit], (switches >> bit) & 1);
         }
      }
      if (device == board->GetAmxMouse())
         ImGui::TextDisabled("%s", Tr("Click on the CPC screen to hand the mouse over, Ctrl+Alt to take it back."));
      ImGui::PopID();
   }
}

///////////////////////////////////////////////////
// AUX socket (CPC Plus / GX4000)

void PeripheralsWindow::DrawAux()
{
   EmulatorEngine* engine = emulation_->GetEngine();
   Motherboard* board = engine->GetMotherboard();
   ImGui::SeparatorText(Tr("AUX socket (Plus)"));
   if (!engine->IsPLUS())
   {
      ImGui::TextDisabled("%s", Tr("Only on the CPC Plus and the GX4000."));
      return;
   }
   IAuxDevice* plugged = board->GetAuxPort()->Device();
   ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.0f);
   if (ImGui::BeginCombo("##aux", plugged != nullptr ? plugged->Name() : "Nothing plugged"))
   {
      if (ImGui::Selectable(Tr("Nothing plugged"), plugged == nullptr)) SetAux("");
      for (IAuxDevice* device : board->AuxCatalog())
      {
         if (ImGui::Selectable(device->Name(), device == plugged)) SetAux(device->Id());
      }
      ImGui::EndCombo();
   }
   if (plugged == board->GetTrojanPhazer())
      ImGui::TextDisabled("%s", Tr("Light on LPEN, trigger on Fire 2 : aim with the pointer, click to shoot."));
}

///////////////////////////////////////////////////
// Settings of the devices plugged, from their declarations

void PeripheralsWindow::DrawSettings()
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   // Each device once, in the order of the connectors : expansion chain, printer, joysticks, AUX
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
   if (devices.empty()) return;

   ImGui::SeparatorText(Tr("Settings of the devices plugged"));
   for (IDevice* device : devices)
   {
      const std::string id = device->Id();
      ImGui::PushID(id.c_str());
      if (ImGui::TreeNodeEx(device->Name(), ImGuiTreeNodeFlags_DefaultOpen))
      {
         // The buttons of the device
         const IDevice::Button* buttons = nullptr;
         const int nb_buttons = device->Buttons(&buttons);
         for (int i = 0; i < nb_buttons; i++)
         {
            if (i > 0) ImGui::SameLine();
            if (ImGui::Button(buttons[i].label))
               message_ = emulation_->GetEngine()->PressDeviceButton(id, buttons[i].key) ? std::string()
                                                                                          : TrFormat("%s : not available", buttons[i].key);
            if (buttons[i].help != nullptr && buttons[i].help[0] != 0 && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", buttons[i].help);
         }
         const IDevice::Setting* settings = nullptr;
         const int count = device->Settings(&settings);
         const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;
         if (ImGui::BeginTable("##settings", 3, flags))
         {
            ImGui::TableSetupColumn(Tr("Setting"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn(Tr("Value"));
            ImGui::TableSetupColumn(Tr("Note"));
            for (int i = 0; i < count; i++)
            {
               const IDevice::Setting& setting = settings[i];
               const std::string value = device->GetSetting(setting.key);
               ImGui::PushID(setting.key);
               ImGui::TableNextRow();
               ImGui::TableNextColumn();
               ImGui::TextUnformatted(setting.label);
               if (setting.help != nullptr && setting.help[0] != 0 && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", setting.help);
               ImGui::TableNextColumn();
               switch (setting.type)
               {
               case IDevice::Setting::Type::Bool:
               {
                  bool on = (value == "1");
                  if (ImGui::Checkbox("##value", &on)) SetDeviceSetting(id, setting.key, on ? "1" : "0");
                  break;
               }
               case IDevice::Setting::Type::Integer:
               {
                  int number = std::atoi(value.c_str());
                  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
                  if (ImGui::InputInt("##value", &number, 1, 10, ImGuiInputTextFlags_EnterReturnsTrue))
                     SetDeviceSetting(id, setting.key, std::to_string(std::clamp(number, setting.min, setting.max)));
                  break;
               }
               case IDevice::Setting::Type::Choice:
               {
                  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
                  if (ImGui::BeginCombo("##value", value.c_str()))
                  {
                     const std::string choices = setting.choices != nullptr ? setting.choices : "";
                     size_t start = 0;
                     while (start <= choices.size())
                     {
                        size_t end = choices.find('|', start);
                        if (end == std::string::npos) end = choices.size();
                        const std::string choice = choices.substr(start, end - start);
                        if (!choice.empty() && ImGui::Selectable(choice.c_str(), choice == value))
                           SetDeviceSetting(id, setting.key, choice);
                        start = end + 1;
                     }
                     ImGui::EndCombo();
                  }
                  break;
               }
               case IDevice::Setting::Type::File:
               case IDevice::Setting::Type::Folder:
               case IDevice::Setting::Type::Image:
               {
                  const bool folder = (setting.type == IDevice::Setting::Type::Folder);
                  const std::string file = std::filesystem::u8path(value).filename().u8string();
                  if (file.empty()) ImGui::TextDisabled("%s", Tr("none"));
                  else ImGui::TextUnformatted(file.c_str());
                  if (!file.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", value.c_str());
                  ImGui::SameLine();
                  if (ImGui::SmallButton(folder ? Tr("Choose...") : Tr("Load..."))) LoadDeviceFile(id, setting.key, setting.filter, folder);
                  if (!value.empty())
                  {
                     ImGui::SameLine();
                     if (ImGui::SmallButton(Tr("Remove"))) SetDeviceSetting(id, setting.key, "");
                  }
                  break;
               }
               }
               ImGui::TableNextColumn();
               const std::string note = device->SettingNote(setting.key);
               if (!note.empty()) ImGui::TextDisabled("%s", note.c_str());
               ImGui::PopID();
            }
            ImGui::EndTable();
         }
         ImGui::TreePop();
      }
      ImGui::PopID();
   }
}

void PeripheralsWindow::SetDeviceSetting(const std::string& id, const std::string& key, const std::string& value)
{
   bool ok = false;
   {
      const Emulation::CommandLock lock(emulation_);
      ok = emulation_->GetEngine()->SetDeviceSetting(id, key, value);
   }
   message_ = ok ? std::string() : TrFormat("%s : %s not taken", key.c_str(), value.c_str());
}

///////////////////////////////////////////////////
// Default of the machine

void PeripheralsWindow::DrawDefaults()
{
   EmulatorEngine* engine = emulation_->GetEngine();
   MachineSettings* settings = engine->GetSettings();
   ImGui::Separator();
   ImGui::BeginDisabled(settings == nullptr);
   if (ImGui::Button(Tr("Keep as the default of this machine")))
   {
      Motherboard* board = engine->GetMotherboard();
      settings->SetExpansionChain(board->GetExpansionChain());
      settings->SetPrinterDevice(board->GetPrinterDeviceId());
      settings->SetJoystickDevice(0, board->GetJoystickDeviceId(0));
      settings->SetJoystickDevice(1, board->GetJoystickDeviceId(1));
      settings->SetAuxDevice(board->GetAuxDeviceId());
      engine->StoreDeviceSettings();
      message_ = settings->Save() ? Tr("Saved in the machine settings.") : Tr("The machine settings could not be saved.");
   }
   ImGui::SameLine();
   if (ImGui::Button(Tr("Back to the default")))
   {
      const Emulation::CommandLock lock(emulation_);
      engine->ApplyPeripherals();
      message_.clear();
   }
   ImGui::EndDisabled();
}

///////////////////////////////////////////////////
// Changes : between two slices

void PeripheralsWindow::SetChain(const std::vector<std::string>& chain)
{
   const Emulation::CommandLock lock(emulation_);
   emulation_->GetEngine()->GetMotherboard()->SetExpansionChain(chain);
   message_.clear();
}

void PeripheralsWindow::SetPrinter(const std::string& id)
{
   const Emulation::CommandLock lock(emulation_);
   emulation_->GetEngine()->GetMotherboard()->SetPrinterDevice(id);
   message_.clear();
}

void PeripheralsWindow::SetAux(const std::string& id)
{
   const Emulation::CommandLock lock(emulation_);
   emulation_->GetEngine()->GetMotherboard()->SetAuxDevice(id);
   message_.clear();
}

void PeripheralsWindow::SetJoystick(int common, const std::string& id)
{
   const Emulation::CommandLock lock(emulation_);
   emulation_->GetEngine()->GetMotherboard()->SetJoystickDevice(common, id);
   message_.clear();
}

///////////////////////////////////////////////////
// DMP 2000 output

void PeripheralsWindow::SaveOutput(Output output)
{
   // Freed by the callback, which is always called (once)
   auto* request = new DialogRequest{ this, output };
   if (output == Output::Text)
      dialogs_->SaveFile(DialogCallback, request, kTextFilters, 2, "DMP2000");
   else
      dialogs_->SaveFile(DialogCallback, request, kPdfFilters, 2, "DMP2000");
}

void PeripheralsWindow::LoadDeviceFile(const std::string& id, const std::string& key, const char* patterns, bool folder)
{
   if (folder)
   {
      // Freed by the callback, which is always called (once)
      auto* request = new DialogRequest{ this, Output::DeviceFile, id, key };
      dialogs_->OpenFolder(DialogCallback, request);
      return;
   }
   // Freed by the callback, which is always called (once) : the filters live in it until then.
   // "*.rom;*.bin" -> "rom;bin"
   auto* request = new DialogRequest{ this, Output::DeviceFile, id, key };
   std::string list = patterns != nullptr ? patterns : "";
   size_t start = 0;
   while (start < list.size())
   {
      size_t end = list.find(';', start);
      if (end == std::string::npos) end = list.size();
      std::string pattern = list.substr(start, end - start);
      if (pattern.rfind("*.", 0) == 0) pattern.erase(0, 2);
      if (!pattern.empty()) request->pattern += (request->pattern.empty() ? "" : ";") + pattern;
      start = end + 1;
   }
   int nb_filters = 0;
   if (!request->pattern.empty()) request->filters[nb_filters++] = { "Files", request->pattern.c_str() };
   request->filters[nb_filters++] = { "All files", "*" };
   dialogs_->OpenFile(DialogCallback, request, request->filters, nb_filters);
}

void SDLCALL PeripheralsWindow::DialogCallback(void* userdata, const char* const* filelist, int /*filter*/)
{
   DialogRequest* request = static_cast<DialogRequest*>(userdata);
   if (filelist == nullptr)
   {
      SDL_Log("File dialog error : %s", SDL_GetError());
   }
   else if (filelist[0] != nullptr)
   {
      std::lock_guard<std::mutex> lock(request->window->results_mutex_);
      request->window->results_.push_back({ request->output, request->id, request->key, filelist[0] });
   }
   delete request;
}

void PeripheralsWindow::HandleDialogResults()
{
   std::vector<DialogResult> results;
   {
      std::lock_guard<std::mutex> lock(results_mutex_);
      results.swap(results_);
   }
   for (const auto& result : results)
   {
      std::string path = result.path;
      if (result.output == Output::DeviceFile)
      {
         SetDeviceSetting(result.id, result.key, path);
         continue;
      }

      const char* extension = (result.output == Output::Pdf) ? ".pdf" : ".txt";
      if (path.find('.', path.find_last_of("/\\") == std::string::npos ? 0 : path.find_last_of("/\\")) == std::string::npos)
         path += extension;

      std::string content;
      {
         const Emulation::CommandLock lock(emulation_);
         Dmp2000* dmp = emulation_->GetEngine()->GetMotherboard()->GetDmp2000();
         content = (result.output == Output::Pdf) ? dmp->Pdf() : dmp->Text();
      }
      std::ofstream file(std::filesystem::u8path(path), std::ios::binary);
      file.write(content.data(), static_cast<std::streamsize>(content.size()));
      message_ = file ? TrFormat("Saved : %s", path.c_str()) : TrFormat("Could not write %s", path.c_str());
   }
}
