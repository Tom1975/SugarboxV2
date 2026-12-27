#pragma once

#include <deque>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

// Questions and file dialogs (main thread). They are the ones of the system, or drawn in the main window when these
// cannot be used : gamescope shows a single window, and a gamepad cannot drive the windows of the system.
class Dialogs
{
public:
   void Init(SDL_Window* window) { window_ = window; }
   // From now on, drawn in the main window
   void SetInWindow(bool in_window) { in_window_ = in_window; }
   // Folder of the file dialogs drawn in the main window, when they are given none
   void SetFolder(const std::string& folder) { folder_ = folder; }

   // The action runs once the user says yes : at once with the windows of the system, else in a next frame
   void Ask(const std::string& message, const char* yes, const char* no, std::function<void()> action);
   void Inform(const std::string& message, bool error = false);

   // As the functions of SDL : the callback is called once, and the filters live until then.
   // name : file name proposed, without its extension
   void OpenFile(SDL_DialogFileCallback callback, void* userdata, const SDL_DialogFileFilter* filters, int nb_filters, const char* location = nullptr);
   void SaveFile(SDL_DialogFileCallback callback, void* userdata, const SDL_DialogFileFilter* filters, int nb_filters, const std::string& name);
   void OpenFolder(SDL_DialogFileCallback callback, void* userdata, const char* location = nullptr);

   // Drawn in the main window : one of them waits for an answer
   bool IsOpen() const { return !questions_.empty() || request_.callback != nullptr; }
   // In the ImGui frame, after the windows
   void Draw();

   // Combo of the drives, the home folder and the removable media : true when one is chosen
   static bool PlacesCombo(std::filesystem::path& place);

protected:
   enum class Mode { Open, Save, Folder };
   struct Question
   {
      std::string message;
      std::string yes;
      // Empty : a message, with a single button
      std::string no;
      std::function<void()> action;
   };
   struct Request
   {
      Mode mode = Mode::Open;
      SDL_DialogFileCallback callback = nullptr;
      void* userdata = nullptr;
      std::vector<std::pair<std::string, std::string>> filters;
   };
   struct Entry
   {
      std::filesystem::path path;
      std::string name;
      bool folder;
   };

   void Start(Mode mode, SDL_DialogFileCallback callback, void* userdata, const SDL_DialogFileFilter* filters, int nb_filters, const char* location);
   void DrawQuestion();
   void DrawFile();
   void ReadFolder(const std::filesystem::path& folder);
   // Hands the path over (empty : cancelled)
   void Finish(const std::string& path);
   // The name typed, with the extension of the filter
   std::filesystem::path SavePath() const;
   void ProposeName(const std::string& name);
   void Save();

   SDL_Window* window_ = nullptr;
   bool in_window_ = false;
   std::deque<Question> questions_;

   Request request_;
   std::string folder_;
   std::filesystem::path shown_folder_;
   std::vector<Entry> entries_;
   int filter_ = 0;
   char name_[256] = {};
   // Save : the file exists, and the user was told
   bool replace_ = false;
   std::string error_;
   bool focus_list_ = false;
};
