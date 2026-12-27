#include "MediaBrowser.h"

#include <algorithm>
#include <cstring>

#include "imgui.h"

#include "Dialogs.h"
#include "GamepadNavigation.h"
#include "Translate.h"

#include "AppSettings.h"
#include "UiStyle.h"
#include "IDisk.h"

namespace
{
   std::string Lower(std::string text)
   {
      for (auto& c : text) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
      return text;
   }

   std::string ExtensionOf(const std::filesystem::path& path)
   {
      std::string extension = path.extension().u8string();
      if (!extension.empty() && extension[0] == '.') extension.erase(0, 1);
      return Lower(extension);
   }

   void Split(const std::string& pattern, std::vector<std::string>& out)
   {
      size_t start = 0;
      while (start <= pattern.size())
      {
         size_t end = pattern.find(';', start);
         if (end == std::string::npos) end = pattern.size();
         std::string item = Lower(pattern.substr(start, end - start));
         if (!item.empty() && item[0] == '*') item.erase(0, 1);
         if (!item.empty() && item[0] == '.') item.erase(0, 1);
         if (!item.empty() && std::find(out.begin(), out.end(), item) == out.end()) out.push_back(item);
         start = end + 1;
      }
   }

   std::string SizeText(std::uintmax_t size)
   {
      char text[32];
      if (size < 1024) std::snprintf(text, sizeof(text), "%u B", static_cast<unsigned>(size));
      else if (size < 1024 * 1024) std::snprintf(text, sizeof(text), "%.1f KB", size / 1024.0);
      else std::snprintf(text, sizeof(text), "%.1f MB", size / (1024.0 * 1024.0));
      return text;
   }

   // A directory entry of AMSDOS : 8 characters of name, 3 of extension, the bit 7 of the extension
   // characters are the attributes (read only, system)
   bool CatalogueName(const std::string& entry, std::string& name, bool& system)
   {
      if (entry.size() < 11) return false;
      std::string base, extension;
      for (int i = 0; i < 8; i++) base += static_cast<char>(entry[i] & 0x7F);
      for (int i = 8; i < 11; i++) extension += static_cast<char>(entry[i] & 0x7F);
      system = (static_cast<unsigned char>(entry[9]) & 0x80) != 0;
      while (!base.empty() && base.back() == ' ') base.pop_back();
      while (!extension.empty() && extension.back() == ' ') extension.pop_back();
      if (base.empty()) return false;
      name = extension.empty() ? base : base + "." + extension;
      return true;
   }
}

void MediaBrowser::Init(DiskBuilder* disk_builder, const std::string& media_pattern)
{
   disk_builder_ = disk_builder;
   Split(media_pattern, extensions_);
   for (const auto& format : disk_builder->GetFormatsList(DiskBuilder::READ))
   {
      Split(format->GetFormatExt(), disk_extensions_);
   }
}

MediaBrowser::MediaKind MediaBrowser::KindOf(const std::filesystem::path& path) const
{
   const std::string extension = ExtensionOf(path);
   if (std::find(disk_extensions_.begin(), disk_extensions_.end(), extension) != disk_extensions_.end()) return MEDIA_DISK;
   if (extension == "cdt" || extension == "tzx" || extension == "wav" || extension == "csw" || extension == "voc") return MEDIA_TAPE;
   if (extension == "sna" || extension == "snr") return MEDIA_SNAPSHOT;
   if (extension == "cpr" || extension == "xpr") return MEDIA_CARTRIDGE;
   if (extension == "csl") return MEDIA_SCRIPT;
   if (extension == "zip") return MEDIA_ARCHIVE;
   return MEDIA_UNKNOWN;
}

void MediaBrowser::ReadFolder(const std::filesystem::path& folder)
{
   folder_ = folder;
   folder_read_ = true;
   entries_.clear();
   std::snprintf(folder_edit_, sizeof(folder_edit_), "%s", folder.u8string().c_str());

   std::error_code error;
   for (std::filesystem::directory_iterator it(folder, std::filesystem::directory_options::skip_permission_denied, error), end;
      !error && it != end; it.increment(error))
   {
      const std::filesystem::directory_entry& item = *it;
      std::error_code status_error;
      const bool is_folder = item.is_directory(status_error);
      const std::string name = item.path().filename().u8string();
      if (name.empty() || name[0] == '.') continue;
      if (!is_folder)
      {
         if (std::find(extensions_.begin(), extensions_.end(), ExtensionOf(item.path())) == extensions_.end()) continue;
      }
      std::error_code size_error;
      const std::uintmax_t size = is_folder ? 0 : item.file_size(size_error);
      entries_.push_back({ item.path(), name, is_folder, size_error ? 0 : size });
   }
   // Folders first, then by name, case ignored
   std::sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) {
      if (a.folder != b.folder) return a.folder;
      return Lower(a.name) < Lower(b.name);
   });
}

void MediaBrowser::ReadCatalogue(const std::string& path)
{
   catalogue_ = Catalogue();
   catalogue_.path = path;
   IDisk* disk = nullptr;
   if (disk_builder_->LoadDisk(path.c_str(), disk) != 0 || disk == nullptr)
   {
      delete disk;
      return;
   }
   catalogue_.read = true;
   IDisk::AutorunType type = IDisk::AUTO_UNKNOWN;
   const std::vector<std::string> entries = disk->GetCat(type, 0);
   catalogue_.cpm = type == IDisk::AUTO_CPM;
   for (const auto& entry : entries)
   {
      std::string name;
      bool system = false;
      if (!CatalogueName(entry, name, system)) continue;
      // One entry per extent of 16 KB : each file once
      if (std::find(catalogue_.files.begin(), catalogue_.files.end(), name) == catalogue_.files.end()) catalogue_.files.push_back(name);
   }
   delete disk;
}

bool MediaBrowser::IsOpened() const
{
   // Chosen without the mouse : by the gamepad
   return ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)
      || (gamepad_ && !ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsMouseReleased(ImGuiMouseButton_Left));
}

MediaBrowser::Action MediaBrowser::Draw(AppSettings& settings, bool gamepad)
{
   Action action;
   gamepad_ = gamepad;
   if (!open_) return action;

   if (!folder_read_)
   {
      std::error_code error;
      std::filesystem::path folder = settings.browser_folder.empty() ? std::filesystem::current_path(error) : std::filesystem::u8path(settings.browser_folder);
      if (!std::filesystem::is_directory(folder, error)) folder = std::filesystem::current_path(error);
      ReadFolder(folder);
   }

   const float font = ImGui::GetFontSize();
   ImGui::SetNextWindowSize(ImVec2(font * 46.0f, font * 28.0f), ImGuiCond_FirstUseEver);
   if (gamepad)
   {
      const ImGuiViewport* viewport = ImGui::GetMainViewport();
      ImGui::SetNextWindowSize(ImVec2(viewport->Size.x * 0.94f, viewport->Size.y * 0.9f));
      ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
   }
   const std::string title = std::string(Tr("Media browser")) + "###mediabrowser";
   if (ImGui::Begin(title.c_str(), &open_))
   {
      if (ImGui::IsWindowAppearing()) focus_list_ = gamepad;
      if (gamepad) ImGui::TextDisabled("%s", Tr("A : open.   Y : parent folder.   Right : details.   L1, R1 : recent media.   B : back to the menu."));
      if (ImGui::BeginTable("##browser", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
      {
         ImGui::TableSetupColumn(Tr("files"), ImGuiTableColumnFlags_WidthStretch, 0.55f);
         ImGui::TableSetupColumn(Tr("preview"), ImGuiTableColumnFlags_WidthStretch, 0.45f);
         ImGui::TableNextRow();
         ImGui::TableNextColumn();
         if (ImGui::BeginTabBar("##sources"))
         {
            const int step = gamepad ? GamepadNavigation::TabStep() : 0;
            if (ImGui::BeginTabItem(Tr("Folder"), nullptr, step < 0 ? ImGuiTabItemFlags_SetSelected : 0))
            {
               if (step < 0) focus_list_ = true;
               DrawEntries(settings, action);
               ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Tr("Recent"), nullptr, step > 0 ? ImGuiTabItemFlags_SetSelected : 0))
            {
               if (step > 0) focus_list_ = true;
               DrawRecent(settings, action);
               ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
         }
         ImGui::TableNextColumn();
         DrawPreview(action);
         ImGui::EndTable();
      }
   }
   ImGui::End();
   return action;
}

void MediaBrowser::DrawEntries(AppSettings& settings, Action& action)
{
   std::filesystem::path go_to;
   const bool up = ImGui::ArrowButton("##up", ImGuiDir_Up) || (gamepad_ && !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false));
   if (up && folder_.has_parent_path() && folder_.parent_path() != folder_) go_to = folder_.parent_path();
   if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Parent folder"));
   ImGui::SameLine();
   Dialogs::PlacesCombo(go_to);
   ImGui::SameLine();
   ImGui::SetNextItemWidth(-FLT_MIN);
   if (ImGui::InputText("##folder", folder_edit_, sizeof(folder_edit_), ImGuiInputTextFlags_EnterReturnsTrue))
   {
      std::error_code error;
      const std::filesystem::path typed = std::filesystem::u8path(folder_edit_);
      if (std::filesystem::is_directory(typed, error)) go_to = typed;
   }
   ImGui::SetNextItemWidth(-FLT_MIN);
   ImGui::InputTextWithHint("##filter", Tr("Filter"), filter_, sizeof(filter_));
   const std::string filter = Lower(filter_);

   if (ImGui::BeginChild("##entries", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened))
   {
      for (const auto& entry : entries_)
      {
         if (!entry.folder && !filter.empty() && Lower(entry.name).find(filter) == std::string::npos) continue;
         const std::string full = entry.path.u8string();
         ImGui::PushID(full.c_str());
         // Room for the icon of the kind of media, drawn after the item
         const float icon = ImGui::GetTextLineHeight();
         const ImVec2 at = ImGui::GetCursorScreenPos();
         ImGui::SetCursorPosX(ImGui::GetCursorPosX() + icon + ImGui::GetStyle().ItemInnerSpacing.x);
         if (entry.folder)
         {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
         }
         if (ImGui::Selectable(entry.name.c_str(), selected_ == full, ImGuiSelectableFlags_AllowDoubleClick))
         {
            if (entry.folder)
            {
               if (IsOpened()) go_to = entry.path;
            }
            else
            {
               selected_ = full;
               if (IsOpened())
               {
                  action.kind = Action::OPEN;
                  action.path = full;
               }
            }
         }
         if (focus_list_)
         {
            focus_list_ = false;
            ImGui::SetKeyboardFocusHere(-1);
         }
         // The media under the gamepad cursor is the one of the preview
         if (gamepad_ && !entry.folder && ImGui::IsItemFocused()) selected_ = full;
         if (!entry.folder && GamepadNavigation::GoesRight()) focus_preview_ = true;
         const MediaKind kind = entry.folder ? MEDIA_UNKNOWN : KindOf(entry.path);
         const ImU32 colour = ImGui::GetColorU32(entry.folder ? ImGuiCol_CheckMark : ImGuiCol_TextDisabled);
         ImDrawList* draw = ImGui::GetWindowDrawList();
         if (entry.folder) UiStyle::DrawIcon(draw, UiStyle::Icon::Open, at, icon, colour);
         else if (kind == MEDIA_DISK) UiStyle::DrawIcon(draw, UiStyle::Icon::Disk, at, icon, colour);
         else if (kind == MEDIA_TAPE) UiStyle::DrawIcon(draw, UiStyle::Icon::Tape, at, icon, colour);
         else if (kind == MEDIA_SNAPSHOT) UiStyle::DrawIcon(draw, UiStyle::Icon::Camera, at, icon, colour);
         else if (kind == MEDIA_SCRIPT) UiStyle::DrawIcon(draw, UiStyle::Icon::Play, at, icon, colour);
         if (entry.folder)
         {
            ImGui::PopStyleColor();
         }
         else if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
         {
            ImGui::SetTooltip("%s", SizeText(entry.size).c_str());
         }
         ImGui::PopID();
      }
   }
   ImGui::EndChild();

   if (!go_to.empty())
   {
      ReadFolder(go_to.lexically_normal());
      focus_list_ = gamepad_;
      settings.browser_folder = folder_.u8string();
   }
}

void MediaBrowser::DrawRecent(AppSettings& settings, Action& action)
{
   if (settings.recent_media.empty())
   {
      ImGui::TextDisabled("%s", Tr("No media loaded yet"));
      return;
   }
   if (ImGui::BeginChild("##recent", ImVec2(0.0f, -ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened))
   {
      for (const auto& path : settings.recent_media)
      {
         const std::filesystem::path file = std::filesystem::u8path(path);
         ImGui::PushID(path.c_str());
         if (ImGui::Selectable(file.filename().u8string().c_str(), selected_ == path, ImGuiSelectableFlags_AllowDoubleClick))
         {
            selected_ = path;
            if (IsOpened())
            {
               action.kind = Action::OPEN;
               action.path = path;
            }
         }
         if (focus_list_)
         {
            focus_list_ = false;
            ImGui::SetKeyboardFocusHere(-1);
         }
         if (gamepad_ && ImGui::IsItemFocused()) selected_ = path;
         if (GamepadNavigation::GoesRight()) focus_preview_ = true;
         if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", path.c_str());
         ImGui::PopID();
      }
   }
   ImGui::EndChild();
   if (ImGui::Button(Tr("Clear the list"))) settings.recent_media.clear();
}

void MediaBrowser::DrawPreview(Action& action)
{
   if (selected_.empty())
   {
      ImGui::TextDisabled("%s", Tr("Choose a media : double-click loads it"));
      return;
   }
   const std::filesystem::path path = std::filesystem::u8path(selected_);
   std::error_code error;
   if (!std::filesystem::is_regular_file(path, error))
   {
      ImGui::TextDisabled(Tr("%s : not found"), path.filename().u8string().c_str());
      return;
   }
   ImGui::TextUnformatted(path.filename().u8string().c_str());
   const MediaKind kind = KindOf(path);
   static const char* kKindNames[] = { "Media", "Disk", "Tape", "Snapshot", "Cartridge", "CSL script", "Archive" };
   ImGui::TextDisabled("%s, %s", Tr(kKindNames[kind]), SizeText(std::filesystem::file_size(path, error)).c_str());
   ImGui::Separator();

   auto focus = [&]() {
      if (focus_preview_) ImGui::SetKeyboardFocusHere(-1);
      focus_preview_ = false;
   };
   auto open = [&](const char* label) {
      if (ImGui::Button(Tr(label)))
      {
         action.kind = Action::OPEN;
         action.path = selected_;
      }
      focus();
   };
   switch (kind)
   {
   case MEDIA_DISK:
   {
      for (int drive = 0; drive < 2; drive++)
      {
         if (drive == 1) ImGui::SameLine();
         if (ImGui::Button(drive == 0 ? Tr("Insert in A") : Tr("Insert in B")))
         {
            action.kind = Action::INSERT_DISK;
            action.path = selected_;
            action.drive = drive;
         }
         focus();
      }
      if (catalogue_.path != selected_) ReadCatalogue(selected_);
      if (!catalogue_.read)
      {
         ImGui::TextDisabled("%s", Tr("Not readable"));
         break;
      }
      if (catalogue_.cpm) ImGui::TextDisabled("%s", Tr("System disk (|CPM)"));
      if (catalogue_.files.empty())
      {
         ImGui::TextDisabled("%s", Tr("No AMSDOS catalogue"));
         break;
      }
      ImGui::TextDisabled("%s", Tr("Click a file : insert in A and run it"));
      if (ImGui::BeginChild("##catalogue", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened))
      {
         for (const auto& file : catalogue_.files)
         {
            if (ImGui::Selectable(file.c_str()))
            {
               action.kind = Action::RUN_FILE;
               action.path = selected_;
               action.file = file;
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("RUN\"%s"), file.c_str());
         }
      }
      ImGui::EndChild();
      break;
   }
   case MEDIA_TAPE:
      open("Insert the tape");
      break;
   case MEDIA_SNAPSHOT:
      open("Load the snapshot");
      break;
   case MEDIA_CARTRIDGE:
      open("Insert the cartridge");
      break;
   case MEDIA_SCRIPT:
      open("Run the script");
      break;
   default:
      open("Open");
      break;
   }
}
