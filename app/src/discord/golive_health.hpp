// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "discord/model.hpp"

namespace discord
{
inline bool golive_remote_play_wanted(const Snapshot &s)
{
    return s.prefs.golive_method == 1 || s.voice.encoder == "failed";
}

inline bool golive_remote_play_ready(const Snapshot &s)
{
    // Not voice.backend: it names the running stream's backend, and lags a method change.
    const auto &d = s.voice.rp_dummy;
    return d.exists && d.activated && d.paired && !d.id.empty() && s.voice.rp_use == d.id;
}

inline std::string golive_next_step(const Snapshot &s)
{
    if (!golive_remote_play_wanted(s) || golive_remote_play_ready(s)) return {};
    const auto &d = s.voice.rp_dummy;
    if (!d.exists) return "Create the local user dcord-live-dummy.";
    if (!d.activated) return "Activate dcord-live-dummy, then restart the PS5.";
    if (!d.paired) return "Pair dcord-live-dummy in Settings > Go Live.";
    return "Select dcord-live-dummy in Settings > Go Live > Pairing.";
}

inline std::string golive_problem(const Snapshot &s)
{
    const auto step = golive_next_step(s);
    if (step.empty()) return {};
    return (s.prefs.golive_method == 1 ? "Remote Play isn't set up. "
                                     : "Go Live can't use this PS5's encoder. ") + step;
}

inline std::vector<HealthCheck> golive_health(const Snapshot &s)
{
    if (!s.prefs_loaded) return {};
    if (s.prefs.golive_method != 1 && s.voice.encoder != "ok" && s.voice.encoder != "failed") return {};
    const auto problem = golive_problem(s);
    return {{"golive", problem.empty() ? HealthStatus::ok : HealthStatus::warn, problem, ""}};
}
} // namespace discord
