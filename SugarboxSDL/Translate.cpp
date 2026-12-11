#include "Translate.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <unordered_map>

#include <SDL3/SDL.h>

namespace
{
   Translate::Language current = Translate::ENGLISH;

   struct Pair
   {
      const char* english;
      const char* translated;
   };

   // French. Keys : the English texts of the code, exactly (a text changed in the code loses its translation
   // until it is changed here too).
   const Pair kFrench[] = {
#include "Translate_fr.inc"
   };

   const std::unordered_map<std::string, const char*>& FrenchTable()
   {
      static const std::unordered_map<std::string, const char*> table = []() {
         std::unordered_map<std::string, const char*> built;
         for (const auto& pair : kFrench) built.emplace(pair.english, pair.translated);
         return built;
      }();
      return table;
   }
}

void Translate::SetLanguage(Language language)
{
   current = (language >= ENGLISH && language < LANGUAGE_COUNT) ? language : ENGLISH;
}

Translate::Language Translate::GetLanguage()
{
   return current;
}

const char* Translate::LanguageName(Language language)
{
   return language == FRENCH ? "Fran\xC3\xA7" "ais" : "English";
}

const char* Translate::LanguageCode(Language language)
{
   return language == FRENCH ? "fr" : "en";
}

Translate::Language Translate::FromCode(const std::string& code)
{
   if (code == "fr") return FRENCH;
   if (code == "en") return ENGLISH;
   return SystemLanguage();
}

Translate::Language Translate::SystemLanguage()
{
   int count = 0;
   SDL_Locale** locales = SDL_GetPreferredLocales(&count);
   Language language = ENGLISH;
   if (locales != nullptr)
   {
      for (int i = 0; i < count && locales[i] != nullptr; i++)
      {
         if (locales[i]->language == nullptr) continue;
         if (std::strcmp(locales[i]->language, "fr") == 0) { language = FRENCH; break; }
         if (std::strcmp(locales[i]->language, "en") == 0) break;
      }
      SDL_free(locales);
   }
   return language;
}

const char* Tr(const char* english)
{
   if (current != Translate::FRENCH || english == nullptr) return english;
   const auto& table = FrenchTable();
   const auto found = table.find(english);
   if (found != table.end()) return found->second;
   // A label with an identifier ("Text##id") : the text is translated, the identifier kept
   const char* id = std::strstr(english, "##");
   if (id == nullptr || id == english) return english;
   const auto text = table.find(std::string(english, id - english));
   if (text == table.end()) return english;
   // Built once : the strings of a node based map do not move
   static std::unordered_map<std::string, std::string> with_id;
   auto& built = with_id[english];
   if (built.empty()) built = std::string(text->second) + id;
   return built.c_str();
}

std::string TrFormat(const char* english_format, ...)
{
   const char* format = Tr(english_format);
   va_list args;
   va_start(args, english_format);
   va_list copy;
   va_copy(copy, args);
   const int size = std::vsnprintf(nullptr, 0, format, copy);
   va_end(copy);
   std::string text(size > 0 ? size : 0, '\0');
   if (size > 0) std::vsnprintf(&text[0], size + 1, format, args);
   va_end(args);
   return text;
}
