// ps5-discord - The interface in the console's language.
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "core/i18n.hpp"

#include <cstddef>
#include <unordered_map>

namespace hui::i18n
{

struct Entry
{
    const char *english;
    const char *translated;
};

// i18n_es.cpp
extern const Entry kSpanish[];
extern const std::size_t kSpanishCount;

namespace
{

Language current = Language::english;

using Table = std::unordered_map<std::string_view, const char *>;

const Table &spanish_table()
{
    static const Table table = [] {
        Table t;
        t.reserve(kSpanishCount);
        for (std::size_t i = 0; i < kSpanishCount; ++i)
            t.emplace(kSpanish[i].english, kSpanish[i].translated);
        return t;
    }();
    return table;
}

const char *find(std::string_view english)
{
    if (current != Language::spanish || english.empty())
        return nullptr;
    const Table &table = spanish_table();
    const auto it = table.find(english);
    return it == table.end() ? nullptr : it->second;
}

} // namespace

void set_system_language(int sce_language)
{
    // SCE_SYSTEM_PARAM_LANG_SPANISH (3) and SPANISH_LA (20).
    set_language(sce_language == 3 || sce_language == 20 ? Language::spanish : Language::english);
}

void set_language(Language language)
{
    current = language;
}

Language language()
{
    return current;
}

const char *tr(const char *english)
{
    if (english == nullptr)
        return english;
    const char *found = find(english);
    return found != nullptr ? found : english;
}

std::string_view tr(std::string_view english)
{
    const char *found = find(english);
    return found != nullptr ? std::string_view(found) : english;
}

} // namespace hui::i18n
