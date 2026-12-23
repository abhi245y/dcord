// ps5-discord - The theme picker.
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "screens/theme_picker.hpp"

#include "screens/style.hpp"
#include "ui/glyphs.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace screens
{

using namespace style;
namespace ui = hui::ui;
using hui::Action;
using hui::Direction;

namespace
{

constexpr int kColumns = 5;
constexpr float kSwatchW = 112.0f, kSwatchH = 78.0f, kGap = 16.0f, kHeading = 50.0f, kPad = 40.0f;
constexpr float kPanelW = 2 * kPad + kColumns * kSwatchW + (kColumns - 1) * kGap;
constexpr Rect kPanel{1920.0f - kMargin - kPanelW, 124.0f, kPanelW, 870.0f};
constexpr Rect kGrid{kPanel.x, kPanel.y + 138.0f, kPanel.w, kPanel.h - 138.0f - 74.0f};

struct Cell
{
    int row = 0, column = 0;
    float x = 0.0f, y = 0.0f; // inside the scrolled content
};

using Cells = std::array<Cell, THEME_COUNT>;

const theme_data &theme_at(int position)
{
    return *theme_by_id(theme_in_order(position));
}

bool heads_group(int position)
{
    return position == 0 || std::strcmp(theme_at(position).group, theme_at(position - 1).group) != 0;
}

// Rows of five; a new group starts a new row under its heading.
Cells layout()
{
    Cells cells;
    int row = -1, column = kColumns;
    float y = -(kSwatchH + kGap);
    for (int i = 0; i < THEME_COUNT; ++i)
    {
        const bool heads = heads_group(i);
        if (heads || column == kColumns)
        {
            column = 0;
            ++row;
            y += kSwatchH + kGap + (heads ? kHeading : 0.0f);
        }
        cells[i] = {row, column, kPad + column * (kSwatchW + kGap), y};
        ++column;
    }
    return cells;
}

int position_of(int id)
{
    for (int i = 0; i < THEME_COUNT; ++i)
        if (theme_in_order(i) == id)
            return i;
    return 0;
}

// Keeps the focused swatch, and the heading of a group's first row, inside the grid.
float scroll_for(const Cells &cells, int at, float from)
{
    const float last = cells.back().y + kSwatchH + kGap;
    const float top = cells[at].y - kHeading - 8.0f, bottom = cells[at].y + kSwatchH + kGap;
    return std::clamp(from, std::max(0.0f, bottom - kGrid.h), std::max(0.0f, std::min(top, last - kGrid.h)));
}

} // namespace

void ThemePicker::open(int saved)
{
    open_ = true;
    pending_ = -1;
    at_ = position_of(saved);
    scroll_.snap(scroll_for(layout(), at_, 0.0f));
}

void ThemePicker::close()
{
    open_ = false;
}

int ThemePicker::chosen() const
{
    return theme_in_order(at_);
}

bool ThemePicker::update(const hui::InputFrame &input, float dt, bool reduced_motion, ui::Feedback &feedback)
{
    const Cells cells = layout();
    int next = at_;
    if (input.nav == Direction::left || input.nav == Direction::right)
        next = std::clamp(at_ + (input.nav == Direction::right ? 1 : -1), 0, THEME_COUNT - 1);
    else if (input.nav == Direction::up || input.nav == Direction::down)
    {
        // The same column a row away, or that row's last swatch.
        const int row = cells[at_].row + (input.nav == Direction::down ? 1 : -1);
        for (int i = 0; i < THEME_COUNT; ++i)
            if (cells[i].row == row && cells[i].column <= cells[at_].column)
                next = i;
    }
    if (next != at_)
    {
        at_ = next;
        feedback.play(hui::audio::Cue::focus);
    }
    scroll_.target = scroll_for(cells, at_, scroll_.target);
    if (reduced_motion)
        scroll_.snap(scroll_.target);
    else
        scroll_.update(dt, 18.0f);
    if (input.is_pressed(Action::confirm))
    {
        open_ = false;
        pending_ = chosen();
        waited_ = 0.0f;
        feedback.play(hui::audio::Cue::select);
        return true;
    }
    if (input.is_pressed(Action::back))
    {
        open_ = false;
        feedback.play(hui::audio::Cue::modal_close);
    }
    return false;
}

int ThemePicker::worn(int saved, bool here, float dt)
{
    if (open_ && here)
        return chosen();
    if (pending_ < 0)
        return saved;
    // A poll already on its way may still carry the old value, so hold on for a moment.
    waited_ += dt;
    if (waited_ > (saved == pending_ ? 1.5f : 5.0f))
    {
        pending_ = -1;
        return saved;
    }
    return pending_;
}

void ThemePicker::draw(DrawList &list, const Ink &ink, int saved) const
{
    const theme_data &focused = theme_at(at_);
    // No scrim: the screen beside the panel shows the theme.
    list.shadow(kPanel, 28.0f, 50.0f, Color::rgb(0, 0.45f));
    list.bordered_rect(kPanel, 28.0f, kRaised, 1.0f, kLine);
    const float left = kPanel.x + kPad;
    ui::text(list, ink.fonts.display, fit(ink.fonts.display, focused.name, 46.0f, kPanel.w - 2 * kPad), left,
             kPanel.y + 76.0f, 46.0f, kText);
    ui::text(list, ink.fonts.regular, theme_in_order(at_) == saved ? "In use" : focused.light ? "Light theme" : "Dark theme", left,
             kPanel.y + 114.0f, 24.0f, kDim);

    const Cells cells = layout();
    list.push_clip(kGrid);
    for (int i = 0; i < THEME_COUNT; ++i)
    {
        const theme_data &t = theme_at(i);
        const Rect r{kGrid.x + cells[i].x, kGrid.y + cells[i].y - scroll_.value, kSwatchW, kSwatchH};
        if (r.y > kGrid.y + kGrid.h || r.y + r.h + kHeading < kGrid.y)
            continue;
        if (heads_group(i))
            ui::text(list, ink.fonts.semibold, t.group, left, r.y - 16.0f, 24.0f, kDim);
        // A small page: its ground, a card with a line of text, the accent.
        paint_swatch(list, t, r, 14.0f);
        const Rect card{r.x + 14.0f, r.y + 16.0f, 58.0f, 46.0f};
        list.rounded_rect(card, 8.0f, Color::rgb(t.role[THEME_SURFACE]));
        list.rounded_rect({card.x + 9.0f, card.y + 12.0f, 40.0f, 6.0f}, 3.0f, Color::rgb(t.role[THEME_TEXT]));
        list.rounded_rect({card.x + 9.0f, card.y + 27.0f, 26.0f, 6.0f}, 3.0f, Color::rgb(t.role[THEME_DIM]));
        list.circle(r.x + r.w - 21.0f, r.cy(), 9.0f, Color::rgb(t.role[THEME_ACCENT]));
        list.bordered_rect(r, 14.0f, Color::rgb(0, 0.0f), 1.5f, kTrack);
        if (theme_in_order(i) == saved) // the one in use
            list.ring(r.x + r.w - 21.0f, r.cy(), 14.0f, 2.5f, Color::rgb(t.role[THEME_TEXT]));
        if (i == at_)
            focus_outline(list, r.inset(-6.0f), 20.0f, 1.0f);
    }
    list.pop_clip();

    const ui::Hint hints[] = {{ui::Button::cross, "Use"}, {ui::Button::circle, "Cancel"}};
    ui::HintLayout layout;
    layout.size = 34.0f;
    layout.text_size = 23.0f;
    layout.cy = kPanel.y + kPanel.h - 38.0f;
    ui::draw_hints(list, ink.fonts, hint_glyphs(), hints, 2, kPanel.x + kPanel.w - kPad, true, layout);
}

} // namespace screens
