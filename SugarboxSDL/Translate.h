#pragma once

#include <string>

// Language of the interface. The texts are written in English in the code ; Tr gives the text of the language
// chosen (the English text when it has no translation). Tr returns a pointer that lives as long as the program.
namespace Translate
{
   enum Language { ENGLISH, FRENCH, LANGUAGE_COUNT };

   void SetLanguage(Language language);
   Language GetLanguage();
   // Name of the language, in that language
   const char* LanguageName(Language language);
   // Code saved in Sugarbox.ini ("en", "fr"), and back (unknown : the language of the system)
   const char* LanguageCode(Language language);
   Language FromCode(const std::string& code);
   // The first language of the system the interface has
   Language SystemLanguage();
}

const char* Tr(const char* english);
// Tr of a printf format, filled with the values : the words can be in another order in the translation
std::string TrFormat(const char* english_format, ...);
