#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "DiskBuilder.h"

class AppSettings;

// Media browser : the folders, the media recently loaded, and what is in the media chosen (catalogue of a
// disk, with a RUN button for each file). It only says what the user asked : the user interface does it.
class MediaBrowser
{
public:
   struct Action
   {
      enum Kind
      {
         NONE,
         // Loaded as a drop on the window would (snapshot, cartridge, tape, script, disk in A)
         OPEN,
         // Disk in a drive
         INSERT_DISK,
         // Disk in A, then RUN"file
         RUN_FILE,
      } kind = NONE;
      std::string path;
      int drive = 0;
      std::string file;
   };

   // media_pattern : the extensions shown, "dsk;ipf;sna..."
   void Init(DiskBuilder* disk_builder, const std::string& media_pattern);
   void Open() { open_ = true; }
   void Close() { open_ = false; }
   bool IsOpen() const { return open_; }

   // The folder shown is kept in the settings ; the recent media come from them
   // gamepad : the window takes the screen, and one press of A opens a folder or loads a media
   Action Draw(AppSettings& settings, bool gamepad = false);

protected:
   struct Entry
   {
      std::filesystem::path path;
      std::string name;
      bool folder;
      std::uintmax_t size;
   };
   // What a disk holds
   struct Catalogue
   {
      std::string path;
      bool read = false;
      bool cpm = false;
      std::vector<std::string> files;
   };
   enum MediaKind { MEDIA_UNKNOWN, MEDIA_DISK, MEDIA_TAPE, MEDIA_SNAPSHOT, MEDIA_CARTRIDGE, MEDIA_SCRIPT, MEDIA_ARCHIVE };

   void ReadFolder(const std::filesystem::path& folder);
   MediaKind KindOf(const std::filesystem::path& path) const;
   void ReadCatalogue(const std::string& path);
   void DrawEntries(AppSettings& settings, Action& action);
   void DrawRecent(AppSettings& settings, Action& action);
   void DrawPreview(Action& action);
   // The line just chosen is to be opened : double-click, or A on a gamepad
   bool IsOpened() const;

   DiskBuilder* disk_builder_ = nullptr;
   std::vector<std::string> disk_extensions_;
   std::vector<std::string> extensions_;
   bool open_ = false;
   bool gamepad_ = false;
   // Focus on the first line of the list (gamepad)
   bool focus_list_ = false;
   // Then on the first button of the preview
   bool focus_preview_ = false;

   std::filesystem::path folder_;
   bool folder_read_ = false;
   std::vector<Entry> entries_;
   char filter_[64] = {};
   char folder_edit_[1024] = {};

   std::string selected_;
   Catalogue catalogue_;
};
