// ps5-discord - A server's own page, between the Servers tab and its chat.
// SPDX-License-Identifier: AGPL-3.0-or-later
//
//   - a header with its icon, name and size, and the voice pill;
//   - its banner (or invite splash, else art);
//   - Voice rooms: who is in each, and Cross joins one;
//   - Text channels: by latest activity, with unread counts and the last line
//     when its history is already loaded.
// Up/Down pick the row, Left/Right walk it, Cross opens a channel.

#include "discord/pictures.hpp"
#include "screens/server.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "screens/style.hpp"
#include "ui/glyphs.hpp"
#include "core/i18n.hpp"

namespace screens
{

namespace
{

using namespace style;
namespace gfx = hui::gfx;
namespace ui = hui::ui;
using hui::Action;
using hui::Direction;

constexpr float kRight = 1920.0f - kMargin;
constexpr float kRowWidth = kRight - kMargin;
constexpr float kGap = 22.0f;

constexpr float kIconR = 58.0f;
constexpr float kIconCy = 96.0f;
constexpr float kBannerY = 184.0f;
constexpr float kBannerH = 296.0f;
constexpr float kRoomsLabel = 540.0f;
constexpr float kRoomY = 562.0f;
constexpr float kRoomW = 560.0f;
constexpr float kRoomH = 210.0f;
constexpr float kChannelsLabel = 836.0f;
constexpr float kChannelY = 858.0f;
constexpr float kChannelW = 420.0f;
constexpr float kChannelH = 120.0f;

} // namespace

void Server::open(const std::string &guild_id)
{
    if (guild_id != guild_id_)
    {
        index_ = {};
        for (hui::tween::Spring &s : scroll_)
            s.snap(0.0f);
        zone_ = kChannels;
    }
    guild_id_ = guild_id;
}

const discord::Guild *Server::find(const discord::Snapshot &s) const
{
    for (const discord::Guild &g : s.guilds)
        if (g.id == guild_id_)
            return &g;
    return nullptr;
}

std::vector<const discord::Channel *> Server::channels(const discord::Guild &g) const
{
    std::vector<const discord::Channel *> out;
    for (const discord::Channel &c : g.channels)
        if (c.kind != discord::ChannelKind::voice)
            out.push_back(&c);
    std::stable_sort(out.begin(), out.end(), [](auto *a, auto *b) { return a->last_ms > b->last_ms; });
    return out;
}

std::vector<const discord::Room *> Server::rooms(const discord::Guild &g) const
{
    std::vector<const discord::Room *> out;
    for (const discord::Room &r : g.rooms)
        out.push_back(&r);
    std::stable_sort(out.begin(), out.end(), [](auto *a, auto *b) { return a->member_count > b->member_count; });
    return out;
}

int Server::count(const discord::Guild &g, int zone) const
{
    return zone == kRooms ? static_cast<int>(g.rooms.size()) : static_cast<int>(channels(g).size());
}

Rect Server::item_rect(int zone, int index) const
{
    const float w = zone == kRooms ? kRoomW : kChannelW;
    const float x = kMargin + static_cast<float>(index) * (w + kGap) - scroll_[static_cast<std::size_t>(zone)].value;
    return zone == kRooms ? Rect{x, kRoomY, w, kRoomH} : Rect{x, kChannelY, w, kChannelH};
}

bool Server::update(const discord::Snapshot &s, const hui::InputFrame &input, float dt, hui::ui::Feedback &feedback)
{
    const discord::Guild *g = find(s);
    if (!g || input.is_pressed(Action::back))
    {
        feedback.play(hui::audio::Cue::back);
        return false; // also when the server is gone (left, or removed)
    }
    if (count(*g, zone_) == 0)
        zone_ = count(*g, kChannels) > 0 ? kChannels : kRooms;
    int &index = index_[static_cast<std::size_t>(zone_)];
    const int n = count(*g, zone_);
    index = std::clamp(index, 0, std::max(0, n - 1));

    if (input.nav == Direction::left || input.nav == Direction::right)
    {
        const int next = index + (input.nav == Direction::right ? 1 : -1);
        if (next >= 0 && next < n)
        {
            index = next;
            feedback.play(hui::audio::Cue::focus, input.nav == Direction::right ? 1.02f : 0.98f);
        }
        else
            feedback.play(hui::audio::Cue::error, 1.0f, 0.0f, 0.5f);
    }
    else if (input.nav == Direction::up || input.nav == Direction::down)
    {
        const int want = input.nav == Direction::up ? kRooms : kChannels;
        if (want != zone_ && count(*g, want) > 0)
        {
            zone_ = want;
            feedback.play(hui::audio::Cue::focus);
        }
        else
            feedback.play(hui::audio::Cue::error, 1.0f, 0.0f, 0.5f);
    }
    if (input.is_pressed(Action::confirm) && n > 0)
    {
        if (zone_ == kChannels)
        {
            open_ = channels(*g)[static_cast<std::size_t>(index_[kChannels])]->id;
            feedback.play(hui::audio::Cue::open);
        }
        else
        {
            room_ = rooms(*g)[static_cast<std::size_t>(index_[kRooms])]->id;
            feedback.play(hui::audio::Cue::open);
        }
    }

    // Each row scrolls to keep its focused card on screen.
    for (int z = 0; z < kZones; ++z)
    {
        hui::tween::Spring &scroll = scroll_[static_cast<std::size_t>(z)];
        const float w = z == kRooms ? kRoomW : kChannelW;
        const float x = static_cast<float>(index_[static_cast<std::size_t>(z)]) * (w + kGap);
        if (x - scroll.target < 0.0f)
            scroll.target = x;
        if (x + w - scroll.target > kRowWidth)
            scroll.target = x + w - kRowWidth;
        scroll.update(dt, 16.0f);
    }
    return true;
}

void Server::draw(const discord::Snapshot &s, DrawList &list) const
{
    const discord::Guild *g = find(s);
    if (!g)
        return;

    // Header.
    art_circle(list, ink_, g->art, initial(g->name), kMargin + kIconR, kIconCy, kIconR, g->icon_url);
    list.ring(kMargin + kIconR, kIconCy, kIconR + 3.0f, 3.0f, kLine);
    const float tx = kMargin + kIconR * 2.0f + 32.0f;
    const float title_w = kRight - voice_dock(list, ink_, s, 46.0f, 64.0f, kRight) - 24.0f - tx;
    ui::text(list, ink_.fonts.display, fit(ink_.fonts.display, g->name, 60.0f, title_w), tx, kIconCy - 4.0f, 60.0f, kText);
    const std::vector<const discord::Channel *> chans = channels(*g);
    std::string sub = Tn("{0} member", "{0} members", g->members, compact(g->members));
    if (g->unread > 0)
        sub += " · " + Tn("{0} mention", "{0} mentions", g->unread);
    ui::text(list, ink_.fonts.regular, sub, tx, kIconCy + 44.0f, 27.0f, kDim);

    // Banner.
    const Rect banner{kMargin, kBannerY, kRowWidth, kBannerH};
    lift(list, banner, kCardRadius);
    // The list shows a small copy; across the whole page the large one takes over once it is here.
    std::string url = g->banner_url;
    if (const auto size = url.rfind("size="); size != std::string::npos)
    {
        const std::string large = url.substr(0, size) + "size=2048";
        if (ink_.art.remote && ink_.art.remote(large).texture)
            url = large;
    }
    scene(list, ink_, g->art, banner, kCardRadius, url);
    list.gradient_rect({banner.x, banner.y + banner.h * 0.55f, banner.w, banner.h * 0.45f}, kCardRadius,
                       kImageDisc.with_alpha(0.0f), kImageDisc.with_alpha(0.45f));

    // Voice rooms.
    row_label(list, ink_, kRoomsLabel, T("Voice rooms"), std::to_string(g->rooms.size()));
    if (g->rooms.empty())
        empty_note(list, ink_, {kMargin, kRoomY, kRowWidth, kRoomH}, T("No voice rooms you can see"),
                   T("Rooms you can join show up here."));
    const std::vector<const discord::Room *> rs = rooms(*g);
    std::vector<discord::ArtIndex> shown; // many rooms share pieces: never two of the five in view
    for (int i = 0; i < static_cast<int>(rs.size()); ++i)
    {
        shown.push_back(discord::next_picture(rs[static_cast<std::size_t>(i)]->art, shown, 4, g->art));
        const Rect r = item_rect(kRooms, i);
        if (r.x > 1920.0f || r.x + r.w < 0.0f)
            continue;
        const discord::Room &room = *rs[static_cast<std::size_t>(i)];
        const bool focused = zone_ == kRooms && index_[kRooms] == i;
        const bool empty = room.member_count == 0;
        if (empty)
            list.push_opacity(0.55f);
        lift(list, r, kCardRadius);
        scene(list, ink_, shown.back(), r, kCardRadius);
        const std::string name = fit(ink_.fonts.semibold, room.name, 32.0f, r.w - 130.0f);
        const std::string in = empty ? std::string(T("Empty")) : Tn("{0} in room", "{0} in room", room.member_count);
        text_veil(list, r, kCardRadius, 106.0f + std::max(ink_.fonts.semibold.measure(name, 32.0f),
                                                          ink_.fonts.regular.measure(in, 24.0f)));
        list.gradient_rect({r.x, r.y + r.h * 0.45f, r.w, r.h * 0.55f}, kCardRadius, kImageScrim.with_alpha(0.0f),
                           kImageScrim.with_alpha(0.65f));
        list.circle(r.x + 58.0f, r.y + 58.0f, 32.0f, kImageDisc.with_alpha(0.8f));
        speaking_bars(list, r.x + 58.0f, r.y + 58.0f, 30.0f, empty ? kOnImageFaint : kOnImageAccent);
        ui::text(list, ink_.fonts.semibold, name, r.x + 106.0f, r.y + 56.0f, 32.0f, kOnImage);
        // Who is in it; who is talking needs the voice connection itself.
        ui::text(list, ink_.fonts.regular, in, r.x + 106.0f, r.y + 90.0f, 24.0f, kOnImageDim);
        const float ay = r.y + r.h - 50.0f;
        float ax = r.x + 52.0f;
        int drawn = 0;
        for (const std::string &id : room.member_ids)
        {
            if (drawn == 4)
                break;
            if (const discord::User *u = discord::find_user(s, id))
            {
                list.circle(ax, ay, 30.0f, kImageDisc);
                discord::User face = *u;
                face.voice_room.clear();
                avatar(list, ink_, face, ax, ay, 26.0f, false);
                ax += 52.0f;
                ++drawn;
            }
        }
        if (room.member_count > drawn)
        {
            list.circle(ax, ay, 30.0f, kImageDisc.with_alpha(0.85f));
            ui::text(list, ink_.fonts.semibold, "+" + std::to_string(room.member_count - drawn), ax, ay + 8.0f, 22.0f,
                     kOnImage, gfx::Align::center);
        }
        if (empty)
            list.pop_opacity();
        if (focused)
        {
            // Cross joins the focused room; the room's own screen follows it.
            const bool here = s.voice.active() && s.voice.channel_id == room.id;
            const Rect join{r.x + r.w - 236.0f, ay - 28.0f, 208.0f, 56.0f};
            list.rounded_rect(join, 28.0f, kImageDisc.with_alpha(0.85f));
            ui::text(list, ink_.fonts.semibold, here ? T("In call") : T("Join"), join.cx(), join.cy() + 9.0f, 24.0f,
                     here ? kOnImageLive : kOnImage, gfx::Align::center);
            focus_outline(list, r, kCardRadius + 4.0f, 1.0f);
        }
    }

    // Text channels.
    row_label(list, ink_, kChannelsLabel, T("Text channels"), std::to_string(chans.size()));
    for (int i = 0; i < static_cast<int>(chans.size()); ++i)
    {
        const Rect r = item_rect(kChannels, i);
        if (r.x > 1920.0f || r.x + r.w < 0.0f)
            continue;
        const discord::Channel &c = *chans[static_cast<std::size_t>(i)];
        card(list, r, 16.0f, c.mentioned ? kMentionTint : kRaised);
        const float icx = r.x + 52.0f, icy = r.cy();
        list.circle(icx, icy, 30.0f, c.mentioned ? kMentionDisc : kRaisedHigh);
        ui::text(list, ink_.fonts.semibold, c.mentioned ? "@" : "#", icx, icy + 13.0f, 36.0f, c.mentioned ? kAccentInk : kText,
                 gfx::Align::center);
        const float x = r.x + 98.0f;
        const std::string when = c.last_ms > 0 ? ago(s.now_ms, c.last_ms) : std::string();
        const float when_w = ink_.fonts.regular.measure(when, 19.0f);
        ui::text(list, ink_.fonts.regular, when, r.x + r.w - 20.0f, r.y + 44.0f, 19.0f, kDim, gfx::Align::right);
        ui::text(list, ink_.fonts.semibold, fit(ink_.fonts.semibold, c.name, 25.0f, r.w - 98.0f - when_w - 32.0f), x,
                 r.y + 46.0f, 25.0f, c.has_unread || c.mentioned ? kText : kDim);
        // The last line when its history is loaded, else what the channel is for.
        std::string line = c.topic.empty() ? c.category : c.topic;
        if (const auto it = s.messages.find(c.id); it != s.messages.end() && it->second && !it->second->empty())
        {
            const discord::Message &m = it->second->back();
            const discord::User *u = discord::find_user(s, m.author_id);
            line = (u ? u->name : m.author_name) + ": " + discord::plain_text(m);
        }
        for (char &ch : line)
            if (ch == '\n')
                ch = ' ';
        float badge_w = 0.0f;
        if (c.unread > 0)
            badge_w = count_badge(list, ink_, c.unread, r.x + r.w - 20.0f, r.y + 84.0f, 34.0f) + 12.0f;
        else if (c.has_unread)
        {
            list.circle(r.x + r.w - 30.0f, r.y + 84.0f, 6.0f, kText);
            badge_w = 28.0f;
        }
        ui::text(list, ink_.fonts.regular, fit(ink_.fonts.regular, line, 22.0f, r.w - 98.0f - 20.0f - badge_w), x,
                 r.y + 90.0f, 22.0f, kTextSoft);
        if (zone_ == kChannels && index_[kChannels] == i)
            focus_outline(list, r, 20.0f, 1.0f);
    }

    ui::Hint hints[3] = {{ui::Button::cross, T("Select")}, {ui::Button::circle, T("Back")}};
    int count = 2;
    if (s.voice.active())
        hints[count++] = {ui::Button::square, T("Voice")};
    ui::HintLayout layout;
    layout.size = 34.0f;
    layout.text_size = 23.0f;
    layout.cy = kHintsBaseline;
    layout.item_gap = 38.0f;
    ui::draw_hints(list, ink_.fonts, hint_glyphs(), hints, count, kRight, true, layout);
}

} // namespace screens
