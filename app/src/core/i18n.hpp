// ps5-discord - The interface in the console's language.
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Text is written in English in the code and looked up here by that English text. A
// string with no translation stays in English, so a missing entry never hides text.
// Strings from the core (errors, notes) pass through tr() when the app reads them.

#pragma once

#include <string>
#include <string_view>

namespace hui::i18n
{

enum class Language
{
    english,
    spanish,
};

// The console's language as sceSystemServiceParamGetInt(1) reports it.
void set_system_language(int sce_language);
void set_language(Language language);
Language language();

// The translation of an English literal, or the literal itself.
const char *tr(const char *english);
// The same for text that is not a literal (from the core): a view of the translation or
// of the argument, so the argument must outlive the result.
std::string_view tr(std::string_view english);
inline std::string tr(const std::string &english)
{
    return std::string(tr(std::string_view(english)));
}

} // namespace hui::i18n

// Marks text the user sees. Functions, not macros: libraries use T as a template parameter.
inline const char *T(const char *text)
{
    return hui::i18n::tr(text);
}
inline std::string T(const std::string &text)
{
    return hui::i18n::tr(text);
}
// Marks text that must stay English where it is written (constant tables, problem ids that are
// compared) and goes through T() where it is drawn. tools/i18n/gen.py checks both.
constexpr const char *TN(const char *text)
{
    return text;
}
