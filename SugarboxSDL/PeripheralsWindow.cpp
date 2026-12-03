#include "PeripheralsWindow.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "imgui.h"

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
   const SDL_DialogFileFilter kRomFilters[] = { { "ROM", "rom;bin" }, { "All files", "*" } };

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
      ImGui::TextUnformatted(label);
   }

   // One line about what the card does
   const char* CardSummary(const std::string& id)
   {
      if (id == "playcity") return "2 x YMZ294, Z84C30 CTC (#F880-#F98x)";
      if (id == "multiface2") return "8 KB ROM, 8 KB RAM, STOP button";
      if (id == "rom_board") return "16 sockets of upper ROMs, selected by #DFxx (ROMDIS)";
      if (id == "lightpen") return "LPEN -> CRTC R16 / R17 ; click on the CPC screen to press the pen (hold to draw)";
      if (id == "magnum_phaser") return "Light gun : LPEN -> CRTC R16 / R17 while the trigger (click) is held";
      return "";
   }
}

void PeripheralsWindow::Init(SDL_Window* window, Emulation* emulation)
{
   window_ = window;
   emulation_ = emulation;
}

void PeripheralsWindow::DrawMenu()
{
   if (ImGui::MenuItem("Peripherals...", nullptr, open_)) open_ = !open_;

   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   const bool multiface = board->GetExpansionPort()->IsPlugged(board->GetMultiface());
   if (ImGui::MenuItem("Multiface II STOP", nullptr, false, multiface)) emulation_->GetEngine()->MultifaceStop();
}

void PeripheralsWindow::DrawStatus()
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   if (board->GetExpansionPort()->IsPlugged(board->GetMultiface()))
   {
      ImGui::SameLine(0.0f, ImGui::GetFontSize());
      Led("MF2", board->GetMultiface()->IsPagedIn(), kLedRed);
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("Multiface II : red while it is paged in");
   }
   if (board->GetPrinterPort()->Device() == board->GetDmp2000())
   {
      ImGui::SameLine(0.0f, ImGui::GetFontSize());
      Led("PRN", board->GetDmp2000()->HasOutput());
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("DMP 2000 : green when something is printed (Machine > Peripherals)");
   }
}

void PeripheralsWindow::Draw()
{
   has_focus_ = false;
   HandleDialogResults();
   if (!open_) return;

   const float font = ImGui::GetFontSize();
   const ImVec2 origin = ImGui::GetMainViewport()->WorkPos;
   ImGui::SetNextWindowPos(ImVec2(origin.x + font * 4.0f, origin.y + font * 3.0f), ImGuiCond_FirstUseEver);
   ImGui::SetNextWindowSize(ImVec2(font * 40.0f, font * 40.0f), ImGuiCond_FirstUseEver);
   SeparateWindow();
   if (!ImGui::Begin("Peripherals", &open_, ImGuiWindowFlags_NoCollapse))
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
   ImGui::SeparatorText("Expansion port");
   const float font = ImGui::GetFontSize();
   const std::vector<std::string> chain = board->GetExpansionChain();

   // The chain, from the CPC : each card passes the bus to the next one
   ImGui::BeginChild("##chain", ImVec2(0.0f, font * 7.5f), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
   if (chain.empty())
   {
      ImGui::TextDisabled("No card. Drag one here from the list below, or click it.");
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
      ImGui::BeginChild("##card", ImVec2(font * 13.0f, font * 6.0f), ImGuiChildFlags_Borders);
      ImGui::TextUnformatted(device->Name());
      ImGui::TextDisabled("%s", CardSummary(chain[i]));
      if (device == board->GetMultiface())
      {
         Led(board->GetMultiface()->IsPagedIn() ? "Paged in" : "Waiting", board->GetMultiface()->IsPagedIn(), kLedRed);
         ImGui::SameLine();
         if (ImGui::SmallButton("STOP")) emulation_->GetEngine()->MultifaceStop();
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
      if (ImGui::SmallButton("Unplug"))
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
   ImGui::TextDisabled("Cards :");
   for (IExpansionDevice* device : board->ExpansionCatalog())
   {
      const std::string id = device->Id();
      if (std::find(chain.begin(), chain.end(), id) != chain.end()) continue;
      ImGui::SameLine();
      ImGui::PushID(id.c_str());
      if (ImGui::Button(device->Name()))
      {
         new_chain.push_back(id);
         changed = true;
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\nClick or drag to plug it (no reset needed)", CardSummary(id));
      if (ImGui::BeginDragDropSource())
      {
         ImGui::SetDragDropPayload(kCardPayload, id.data(), id.size());
         ImGui::TextUnformatted(device->Name());
         ImGui::EndDragDropSource();
      }
      ImGui::PopID();
   }

   if (changed) SetChain(new_chain);

   if (board->GetExpansionPort()->IsPlugged(board->GetRomBoard())) DrawRomBoard();
}

void PeripheralsWindow::DrawRomBoard()
{
   RomBoard* roms = emulation_->GetEngine()->GetMotherboard()->GetRomBoard();
   if (!ImGui::TreeNodeEx("ROM board sockets", ImGuiTreeNodeFlags_DefaultOpen)) return;
   ImGui::TextDisabled("A filled socket takes the place of the ROM of the CPC with that number (reset to run its init).");
   const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
   if (ImGui::BeginTable("##sockets", 4, flags))
   {
      ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("ROM");
      ImGui::TableSetupColumn("File");
      ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableHeadersRow();
      for (int socket = 0; socket < RomBoard::kNbSockets; socket++)
      {
         ImGui::PushID(socket);
         ImGui::TableNextRow();
         ImGui::TableNextColumn();
         if (roms->Latch() == socket) ImGui::TextColored(kLedOn, "%d", socket);
         else ImGui::Text("%d", socket);
         ImGui::TableNextColumn();
         if (roms->IsFilled(socket))
         {
            const std::string name = roms->RomName(socket);
            ImGui::TextUnformatted(name.empty() ? "(no name)" : name.c_str());
         }
         else
         {
            ImGui::TextDisabled("empty");
         }
         ImGui::TableNextColumn();
         const std::string file = std::filesystem::u8path(roms->Source(socket)).filename().u8string();
         ImGui::TextUnformatted(file.c_str());
         if (!file.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", roms->Source(socket).c_str());
         ImGui::TableNextColumn();
         if (ImGui::SmallButton("Load...")) LoadRomSocket(socket);
         if (roms->IsFilled(socket))
         {
            ImGui::SameLine();
            if (ImGui::SmallButton("Empty"))
            {
               const Emulation::CommandLock lock(emulation_);
               emulation_->GetEngine()->LoadRomBoardSocket(socket, "");
            }
         }
         ImGui::PopID();
      }
      ImGui::EndTable();
   }
   ImGui::TreePop();
}

///////////////////////////////////////////////////
// Printer connector

void PeripheralsWindow::DrawPrinter()
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   ImGui::SeparatorText("Printer port");

   IPrinterDevice* plugged = board->GetPrinterPort()->Device();
   ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.0f);
   if (ImGui::BeginCombo("Device", plugged != nullptr ? plugged->Name() : "Nothing plugged"))
   {
      if (ImGui::Selectable("Nothing plugged", plugged == nullptr)) SetPrinter("");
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
      bool auto_line_feed = dmp->AutoLineFeed();
      if (ImGui::Checkbox("Line feed after each carriage return (DIP switch)", &auto_line_feed))
      {
         const Emulation::CommandLock lock(emulation_);
         dmp->SetAutoLineFeed(auto_line_feed);
      }
      const std::string text = dmp->Text();
      size_t pages = 0;
      for (const auto& page : dmp->Pages())
         if (!page.glyphs.empty() || !page.dots.empty()) ++pages;
      ImGui::Text("Printed : %zu page(s), %zu character(s) of text", pages, text.size());
      const bool output = dmp->HasOutput();
      ImGui::BeginDisabled(!output);
      if (ImGui::Button("Save as text...")) SaveOutput(Output::Text);
      ImGui::SameLine();
      if (ImGui::Button("Save as PDF...")) SaveOutput(Output::Pdf);
      ImGui::SameLine();
      if (ImGui::Button("New paper"))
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
   ImGui::SeparatorText("Joystick port");
   static const char* kCommons[2] = { "COM1 (row 9)", "COM2 (row 6, through the first)" };
   static const char* kSwitches[7] = { "Up", "Down", "Left", "Right", "Fire bit 4", "Fire bit 5", "Fire bit 6" };
   for (int common = 0; common < 2; common++)
   {
      ImGui::PushID(common);
      IJoystickDevice* device = board->GetJoystickPort()->Device(common);
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
      if (ImGui::BeginCombo(kCommons[common], device != nullptr ? device->Name() : "Nothing plugged"))
      {
         if (ImGui::Selectable("Nothing plugged", device == nullptr)) SetJoystick(common, "");
         for (IJoystickDevice* candidate : board->JoystickCatalog(common))
         {
            if (ImGui::Selectable(candidate->Name(), candidate == device)) SetJoystick(common, candidate->Id());
         }
         ImGui::EndCombo();
      }
      if (common == 1 && ImGui::IsItemHovered())
         ImGui::SetTooltip("As on the real CPC, the second joystick types the keys 6, 5, R, T, G, F, B and V");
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
         ImGui::TextDisabled("Click on the CPC screen to hand the mouse over, Ctrl+Alt to take it back.");
      ImGui::PopID();
   }
}

///////////////////////////////////////////////////
// AUX socket (CPC Plus / GX4000)

void PeripheralsWindow::DrawAux()
{
   EmulatorEngine* engine = emulation_->GetEngine();
   Motherboard* board = engine->GetMotherboard();
   ImGui::SeparatorText("AUX socket (Plus)");
   if (!engine->IsPLUS())
   {
      ImGui::TextDisabled("Only on the CPC Plus and the GX4000.");
      return;
   }
   IAuxDevice* plugged = board->GetAuxPort()->Device();
   ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.0f);
   if (ImGui::BeginCombo("##aux", plugged != nullptr ? plugged->Name() : "Nothing plugged"))
   {
      if (ImGui::Selectable("Nothing plugged", plugged == nullptr)) SetAux("");
      for (IAuxDevice* device : board->AuxCatalog())
      {
         if (ImGui::Selectable(device->Name(), device == plugged)) SetAux(device->Id());
      }
      ImGui::EndCombo();
   }
   if (plugged == board->GetTrojanPhazer())
      ImGui::TextDisabled("Light on LPEN, trigger on Fire 2 : aim with the pointer, click to shoot.");
}

///////////////////////////////////////////////////
// Default of the machine

void PeripheralsWindow::DrawDefaults()
{
   EmulatorEngine* engine = emulation_->GetEngine();
   MachineSettings* settings = engine->GetSettings();
   ImGui::Separator();
   ImGui::BeginDisabled(settings == nullptr);
   if (ImGui::Button("Keep as the default of this machine"))
   {
      Motherboard* board = engine->GetMotherboard();
      settings->SetExpansionChain(board->GetExpansionChain());
      settings->SetPrinterDevice(board->GetPrinterDeviceId());
      settings->SetJoystickDevice(0, board->GetJoystickDeviceId(0));
      settings->SetJoystickDevice(1, board->GetJoystickDeviceId(1));
      settings->SetAuxDevice(board->GetAuxDeviceId());
      settings->SetDmp2000AutoLineFeed(board->GetDmp2000()->AutoLineFeed());
      for (int socket = 0; socket < RomBoard::kNbSockets; socket++)
         settings->SetRomBoardSocket(socket, board->GetRomBoard()->Source(socket));
      message_ = settings->Save() ? "Saved in the machine settings." : "The machine settings could not be saved.";
   }
   ImGui::SameLine();
   if (ImGui::Button("Back to the default"))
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
   auto* request = new DialogRequest{ this, output, 0 };
   if (output == Output::Text)
      SDL_ShowSaveFileDialog(DialogCallback, request, window_, kTextFilters, 2, nullptr);
   else
      SDL_ShowSaveFileDialog(DialogCallback, request, window_, kPdfFilters, 2, nullptr);
}

void PeripheralsWindow::LoadRomSocket(int socket)
{
   // Freed by the callback, which is always called (once)
   auto* request = new DialogRequest{ this, Output::RomSocket, socket };
   SDL_ShowOpenFileDialog(DialogCallback, request, window_, kRomFilters, 2, nullptr, false);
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
      request->window->results_.push_back({ request->output, request->socket, filelist[0] });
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
      if (result.output == Output::RomSocket)
      {
         bool loaded = false;
         {
            const Emulation::CommandLock lock(emulation_);
            loaded = emulation_->GetEngine()->LoadRomBoardSocket(result.socket, path);
         }
         message_ = loaded ? "" : "Could not read " + path;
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
      message_ = file ? "Saved : " + path : "Could not write " + path;
   }
}
