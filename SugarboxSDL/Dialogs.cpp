#include "Dialogs.h"

#include <algorithm>
#include <cctype>
#include <fstream>

#include "imgui.h"

#include "Translate.h"

namespace
{
   std::string Lower(std::string text)
   {
      for (auto& c : text) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
      return text;
   }

   std::string Extension(const std::filesystem::path& path)
   {
      std::string extension = Lower(path.extension().u8string());
      if (!extension.empty()) extension.erase(0, 1);
      return extension;
   }

   // pattern : "rom;bin", or "*"
   bool Matches(const std::filesystem::path& path, const std::string& pattern)
   {
      if (pattern.empty() || pattern == "*") return true;
      return (";" + Lower(pattern) + ";").find(";" + Extension(path) + ";") != std::string::npos;
   }

   std::string FirstExtension(const std::string& pattern)
   {
      return pattern == "*" ? std::string() : Lower(pattern.substr(0, pattern.find(';')));
   }

   std::vector<std::filesystem::path> Places()
   {
      std::vector<std::filesystem::path> places;
      const char* home = SDL_GetUserFolder(SDL_FOLDER_HOME);
      if (home != nullptr) places.push_back(std::filesystem::u8path(home));
      std::error_code error;
#ifdef _WIN32
      for (char drive = 'C'; drive <= 'Z'; drive++)
      {
         const std::filesystem::path root = std::string(1, drive) + ":\\";
         if (std::filesystem::exists(root, error)) places.push_back(root);
      }
#else
      places.push_back("/");
      // SD cards and USB drives : /run/media/user/name, /run/media/name (SteamOS), /media/user/name, /Volumes/name
      const char* user = SDL_getenv("USER");
      for (const char* root : { "/run/media", "/media", "/Volumes" })
      {
         for (std::filesystem::directory_iterator it(root, error), end; !error && it != end; it.increment(error))
         {
            std::error_code ignored;
            if (!it->is_directory(ignored)) continue;
            if (user == nullptr || it->path().filename() != user)
            {
               places.push_back(it->path());
               continue;
            }
            for (std::filesystem::directory_iterator media(it->path(), ignored), last; !ignored && media != last; media.increment(ignored))
            {
               places.push_back(media->path());
            }
         }
      }
#endif
      return places;
   }
}

///////////////////////////////////////////////////
// Questions

void Dialogs::Ask(const std::string& message, const char* yes, const char* no, std::function<void()> action)
{
   if (in_window_)
   {
      questions_.push_back({ message, yes, no, std::move(action) });
      return;
   }
   const SDL_MessageBoxButtonData buttons[] = {
      { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, no },
      { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, yes } };
   SDL_MessageBoxData data = {};
   data.flags = SDL_MESSAGEBOX_WARNING;
   data.window = window_;
   data.title = "Sugarbox";
   data.message = message.c_str();
   data.numbuttons = 2;
   data.buttons = buttons;
   int button = 0;
   if (SDL_ShowMessageBox(&data, &button) && button == 1) action();
}

void Dialogs::Inform(const std::string& message, bool error)
{
   if (in_window_) questions_.push_back({ message, Tr("OK"), std::string(), nullptr });
   else SDL_ShowSimpleMessageBox(error ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION, "Sugarbox", message.c_str(), window_);
}

void Dialogs::Draw()
{
   DrawFile();
   DrawQuestion();
}

void Dialogs::DrawQuestion()
{
   if (questions_.empty()) return;
   const char* title = "Sugarbox###question";
   if (!ImGui::IsPopupOpen(title)) ImGui::OpenPopup(title);
   ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
   if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) return;
   const Question& question = questions_.front();
   ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34.0f);
   ImGui::TextUnformatted(question.message.c_str());
   ImGui::PopTextWrapPos();
   ImGui::Spacing();
   const ImVec2 size(ImGui::GetFontSize() * 9.0f, 0.0f);
   bool refused = !ImGui::IsWindowAppearing() && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
   if (!question.no.empty())
   {
      if (ImGui::Button(question.no.c_str(), size)) refused = true;
      ImGui::SetItemDefaultFocus();
      ImGui::SameLine();
   }
   const bool accepted = ImGui::Button(question.yes.c_str(), size);
   if (question.no.empty()) ImGui::SetItemDefaultFocus();
   if (refused || accepted) ImGui::CloseCurrentPopup();
   ImGui::EndPopup();
   if (refused || accepted)
   {
      // Taken out first : the action may ask something else
      const std::function<void()> action = std::move(questions_.front().action);
      questions_.pop_front();
      if (accepted && action) action();
   }
}

///////////////////////////////////////////////////
// Files

void Dialogs::OpenFile(SDL_DialogFileCallback callback, void* userdata, const SDL_DialogFileFilter* filters, int nb_filters, const char* location)
{
   if (in_window_) Start(Mode::Open, callback, userdata, filters, nb_filters, location);
   else SDL_ShowOpenFileDialog(callback, userdata, window_, filters, nb_filters, location, false);
}

void Dialogs::SaveFile(SDL_DialogFileCallback callback, void* userdata, const SDL_DialogFileFilter* filters, int nb_filters, const std::string& name)
{
   if (!in_window_)
   {
      SDL_ShowSaveFileDialog(callback, userdata, window_, filters, nb_filters, nullptr);
      return;
   }
   Start(Mode::Save, callback, userdata, filters, nb_filters, nullptr);
   ProposeName(name);
}

void Dialogs::OpenFolder(SDL_DialogFileCallback callback, void* userdata, const char* location)
{
   if (in_window_) Start(Mode::Folder, callback, userdata, nullptr, 0, location);
   else SDL_ShowOpenFolderDialog(callback, userdata, window_, location, false);
}

void Dialogs::Start(Mode mode, SDL_DialogFileCallback callback, void* userdata, const SDL_DialogFileFilter* filters, int nb_filters, const char* location)
{
   if (request_.callback != nullptr) Finish(std::string());
   request_.mode = mode;
   request_.callback = callback;
   request_.userdata = userdata;
   request_.filters.clear();
   for (int i = 0; i < nb_filters; i++) request_.filters.emplace_back(filters[i].name, filters[i].pattern);
   filter_ = 0;
   name_[0] = 0;
   replace_ = false;
   error_.clear();

   std::error_code error;
   std::filesystem::path folder = std::filesystem::u8path(location != nullptr ? std::string(location) : folder_);
   if (folder.empty() || !std::filesystem::is_directory(folder, error)) folder = std::filesystem::u8path(folder_);
   if (folder.empty() || !std::filesystem::is_directory(folder, error)) folder = std::filesystem::current_path(error);
   ReadFolder(folder);
   // Save : the name is already proposed, the button is what comes first. Folder : the one shown may be the good one
   focus_list_ = mode == Mode::Open;
}

void Dialogs::ReadFolder(const std::filesystem::path& folder)
{
   std::error_code error;
   shown_folder_ = std::filesystem::absolute(folder, error).lexically_normal();
   entries_.clear();
   for (std::filesystem::directory_iterator it(shown_folder_, std::filesystem::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
   {
      std::error_code ignored;
      const std::string name = it->path().filename().u8string();
      if (name.empty() || name[0] == '.') continue;
      entries_.push_back({ it->path(), name, it->is_directory(ignored) });
   }
   std::sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) {
      if (a.folder != b.folder) return a.folder;
      return Lower(a.name) < Lower(b.name);
   });
   focus_list_ = true;
   replace_ = false;
}

void Dialogs::Finish(const std::string& path)
{
   const SDL_DialogFileCallback callback = request_.callback;
   request_.callback = nullptr;
   const char* files[2] = { path.empty() ? nullptr : path.c_str(), nullptr };
   callback(request_.userdata, files, filter_);
}

std::filesystem::path Dialogs::SavePath() const
{
   std::string name = name_;
   const std::string pattern = request_.filters.empty() ? std::string() : request_.filters[filter_].second;
   const std::string extension = FirstExtension(pattern);
   if (!extension.empty() && !Matches(std::filesystem::u8path(name), pattern)) name += "." + extension;
   return shown_folder_ / std::filesystem::u8path(name);
}

void Dialogs::ProposeName(const std::string& name)
{
   // The first one free : nothing is replaced unless it is asked
   std::error_code error;
   for (int number = 1; number < 1000; number++)
   {
      SDL_snprintf(name_, sizeof(name_), number == 1 ? "%s" : "%s_%d", name.empty() ? "Sugarbox" : name.c_str(), number);
      if (!std::filesystem::exists(SavePath(), error)) return;
   }
}

void Dialogs::Save()
{
   if (name_[0] == 0)
   {
      error_ = Tr("Type a name.");
      return;
   }
   const std::filesystem::path path = SavePath();
   std::error_code error;
   const bool exists = std::filesystem::exists(path, error);
   if (exists && !replace_)
   {
      replace_ = true;
      error_ = TrFormat("%s already exists.", path.filename().u8string().c_str());
      return;
   }
   // Said here, where another folder can be chosen
   const bool writable = std::ofstream(path, std::ios::binary | std::ios::app).is_open();
   if (!exists) std::filesystem::remove(path, error);
   if (!writable)
   {
      error_ = TrFormat("Could not write %s", path.u8string().c_str());
      return;
   }
   Finish(path.u8string());
}

bool Dialogs::PlacesCombo(std::filesystem::path& place)
{
   bool chosen = false;
   if (!ImGui::BeginCombo("##places", Tr("Places"), ImGuiComboFlags_WidthFitPreview | ImGuiComboFlags_HeightLarge)) return false;
   // Read when it opens : the drives may be slow
   static std::vector<std::filesystem::path> places;
   if (ImGui::IsWindowAppearing()) places = Places();
   for (const auto& entry : places)
   {
      if (ImGui::Selectable(entry.u8string().c_str()))
      {
         place = entry;
         chosen = true;
      }
   }
   ImGui::EndCombo();
   return chosen;
}

void Dialogs::DrawFile()
{
   if (request_.callback == nullptr) return;
   const std::string title = std::string(request_.mode == Mode::Save ? Tr("Save") : (request_.mode == Mode::Folder ? Tr("Choose a folder") : Tr("Open"))) + "###filedialog";
   if (!ImGui::IsPopupOpen(title.c_str())) ImGui::OpenPopup(title.c_str());
   const ImGuiViewport* viewport = ImGui::GetMainViewport();
   ImGui::SetNextWindowSize(ImVec2(viewport->Size.x * 0.8f, viewport->Size.y * 0.86f));
   ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
   if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) return;

   // A combo or the text keyboard takes B first
   const bool free = !ImGui::GetIO().WantTextInput && !ImGui::IsWindowAppearing() && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
   bool cancelled = free && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
   std::string chosen;
   std::filesystem::path go_to;

   if (request_.mode == Mode::Save) ImGui::TextDisabled("%s", Tr("A : choose.   Y : parent folder.   Start : save.   B : cancel."));
   else ImGui::TextDisabled("%s", Tr("A : choose.   Y : parent folder.   B : cancel."));

   const bool up = ImGui::ArrowButton("##up", ImGuiDir_Up) || (free && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false));
   if (up && shown_folder_.has_parent_path() && shown_folder_.parent_path() != shown_folder_) go_to = shown_folder_.parent_path();
   ImGui::SameLine();
   PlacesCombo(go_to);
   ImGui::SameLine();
   ImGui::TextUnformatted(shown_folder_.u8string().c_str());

   // The buttons are under the list
   const int lines = request_.mode == Mode::Save ? 3 : (request_.filters.size() > 1 ? 2 : 1);
   if (ImGui::BeginChild("##files", ImVec2(0.0f, -ImGui::GetFrameHeightWithSpacing() * lines), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened))
   {
      const std::string pattern = request_.filters.empty() ? std::string("*") : request_.filters[filter_].second;
      for (const auto& entry : entries_)
      {
         if (!entry.folder && (request_.mode == Mode::Folder || !Matches(entry.path, pattern))) continue;
         if (entry.folder) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
         const std::string label = entry.folder ? entry.name + "/" : entry.name;
         if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_NoAutoClosePopups))
         {
            if (entry.folder) go_to = entry.path;
            else if (request_.mode == Mode::Open) chosen = entry.path.u8string();
            else
            {
               SDL_strlcpy(name_, entry.name.c_str(), sizeof(name_));
               replace_ = false;
               error_.clear();
            }
         }
         if (entry.folder) ImGui::PopStyleColor();
         if (focus_list_)
         {
            focus_list_ = false;
            ImGui::SetKeyboardFocusHere(-1);
         }
      }
   }
   ImGui::EndChild();

   const float label_width = ImGui::GetFontSize() * 6.0f;
   if (request_.mode == Mode::Save)
   {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(Tr("Name"));
      ImGui::SameLine(label_width);
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::InputText("##name", name_, sizeof(name_)))
      {
         replace_ = false;
         error_.clear();
      }
   }
   if (request_.mode == Mode::Save || request_.filters.size() > 1)
   {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(Tr("Type"));
      ImGui::SameLine(label_width);
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.0f);
      if (!request_.filters.empty() && ImGui::BeginCombo("##type", Tr(request_.filters[filter_].first.c_str())))
      {
         for (int i = 0; i < static_cast<int>(request_.filters.size()); i++)
         {
            if (!ImGui::Selectable(Tr(request_.filters[i].first.c_str()), i == filter_)) continue;
            // The extension follows the type
            if (request_.mode == Mode::Save && Extension(std::filesystem::u8path(name_)) == FirstExtension(request_.filters[filter_].second))
            {
               SDL_strlcpy(name_, std::filesystem::u8path(name_).stem().u8string().c_str(), sizeof(name_));
            }
            filter_ = i;
            replace_ = false;
            error_.clear();
         }
         ImGui::EndCombo();
      }
   }
   const ImVec2 size(ImGui::GetFontSize() * 9.0f, 0.0f);
   if (request_.mode == Mode::Save)
   {
      if (ImGui::Button(replace_ ? Tr("Replace") : Tr("Save"), size) || (free && ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false))) Save();
      if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(-1);
      ImGui::SameLine();
   }
   else if (request_.mode == Mode::Folder)
   {
      if (ImGui::Button(Tr("This folder"), size)) chosen = shown_folder_.u8string();
      if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(-1);
      ImGui::SameLine();
   }
   if (ImGui::Button(Tr("Cancel"), size)) cancelled = true;
   if (!error_.empty())
   {
      ImGui::SameLine();
      ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%s", error_.c_str());
   }

   if (!go_to.empty()) ReadFolder(go_to);
   if (cancelled || !chosen.empty()) Finish(chosen);
   if (request_.callback == nullptr) ImGui::CloseCurrentPopup();
   ImGui::EndPopup();
}
