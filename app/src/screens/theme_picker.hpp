// ps5-discord - The theme picker: swatches in a side panel, tried on live as focus moves.
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "core/input.hpp"
#include "core/tween.hpp"
#include "discord/model.hpp"
#include "screens/draw.hpp"

namespace screens
{

class ThemePicker
{
  public:
    void open(int saved);
    void close();
    bool is_open() const { return open_; }
    // True when Cross accepted the focused theme (chosen() is its id).
    bool update(const hui::InputFrame &input, float dt, bool reduced_motion, hui::ui::Feedback &feedback);
    int chosen() const;
    // The theme to wear now: the focused one while the panel is up, the accepted one until
    // the snapshot has it, else the saved one. here: the settings are the screen in front.
    int worn(int saved, bool here, float dt);
    void draw(DrawList &list, const Ink &ink, int saved) const;

  private:
    bool open_ = false;
    int at_ = 0;          // position in the picker's order
    int pending_ = -1;    // accepted, not in the snapshot yet
    float waited_ = 0.0f; // since it was accepted
    hui::tween::Spring scroll_;
};

} // namespace screens
