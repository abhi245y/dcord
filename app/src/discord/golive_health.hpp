// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "discord/model.hpp"

namespace discord
{
inline bool golive_remote_play_wanted(const Snapshot &s)
{
    return s.prefs.golive_method == 1 || s.voice.encoder_failed;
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
    if (s.prefs.golive_method != 1 && !s.voice.encoder_present) return {};
    if (s.prefs.golive_method == 0)
    {
        const auto &state = s.voice.encoder;
        if (state == "testing" || s.voice.encoder_h265 == "testing")
            return {{"golive", HealthStatus::running, "Testing the encoder. This takes a few seconds.", ""}};
        if (state == "refused")
            return {{"golive", HealthStatus::warn, s.voice.active() ? "The encoder didn't work this time. Leave the call, then check again in 10 minutes."
                                                       : "The encoder didn't work this time. Check again in 10 minutes.", ""}};
        if (state == "stuck")
            return {{"golive", HealthStatus::warn, "The encoder is stuck. Restart the PS5.", ""}};
        if (state != "ok" && state != "failed")
            return {{"golive", HealthStatus::info, s.voice.active() ? "Not tested yet. Leave the call, then press Check again."
                                                       : "Not tested yet. Press Check again.", ""}};
    }
    if (s.prefs.golive_method == 0 && s.voice.encoder == "ok" && s.voice.encoder_h265 == "refused")
        return {{"golive", HealthStatus::ok, "Go Live uses H.264. H.265 didn't work on this firmware.", ""}};
    auto problem = golive_problem(s);
    const bool warn = !problem.empty();
    if (s.prefs.golive_method == 0 && s.voice.encoder_failed && golive_remote_play_ready(s))
        problem = s.voice.active()
            ? "Go Live uses Remote Play because the encoder didn't work. Leave the call, then check again to retest."
            : "Go Live uses Remote Play because the encoder didn't work. Check again to retest.";
    return {{"golive", warn ? HealthStatus::warn : HealthStatus::ok, problem, ""}};
}
} // namespace discord
