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
    return d.exists && d.activated && !d.restart_needed && d.remote_play != "off" && d.paired &&
           !d.id.empty() && s.voice.rp_use == d.id;
}

// One refusal can be a busy encoder, so Dcord doesn't switch by itself yet, but the user may.
inline bool golive_remote_play_offered(const Snapshot &s)
{
    return golive_remote_play_wanted(s) || s.voice.encoder == "refused";
}

inline std::string golive_problem(const Snapshot &s)
{
    if (!golive_remote_play_wanted(s) || golive_remote_play_ready(s)) return {};
    return s.prefs.golive_method == 1 ? "Go Live needs Remote Play, which isn't set up."
                                      : "Go Live can't use this PS5's encoder. Set up Remote Play instead.";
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
        if (state == "refused" && golive_remote_play_ready(s))
            return {{"golive", HealthStatus::ok, "Remote Play is ready. To always use it, choose it in Settings > Go Live > Capture method.", ""}};
        if (state == "refused")
            return {{"golive", HealthStatus::warn, s.voice.active() ? "The encoder didn't work. Leave the call to check again or set up Remote Play."
                                                       : "The encoder didn't work. Check again, or set up Remote Play instead.", ""}};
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
