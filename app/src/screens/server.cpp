// ps5-discord - A server's own page, between the Servers tab and its chat.
// SPDX-License-Identifier: AGPL-3.0-or-later
//
//   - its banner (or invite splash, else art), with its icon, name and size, the voice pill,
//     and what is going on right now: friends in voice, the latest mention. Without either
//     it is low, and the text channels get a third line;
//   - Voice rooms: who is in each, and Cross joins one;
//   - Text channels: by latest activity, with unread counts and the last line
//     when its history is already loaded;
//   - Latest messages, below the fold: what Dcord has of all text channels, new ones as they
//     come in. It loads none itself: opened chats, their server's news, and mentions.
// Up/Down pick the row, Left/Right walk it, Cross opens a channel or joins a room.

#include "discord/pictures.hpp"
#include "screens/server.hpp"

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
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

constexpr Rect kBanner{kMargin, 36.0f, kRowWidth, 336.0f};
constexpr float kInset = 26.0f;
constexpr float kIconR = 50.0f;
constexpr float kIconCy = kBanner.y + kInset + kIconR;
constexpr float kQuiet = 156.0f; // how much lower the banner is without cards
constexpr int kNowCards = 2;
constexpr float kNowW = (kRowWidth - 2.0f * kInset - (kNowCards - 1) * kGap) / kNowCards;
constexpr float kNowH = 166.0f;
constexpr float kNowY = kBanner.y + kBanner.h - kInset - kNowH;
constexpr float kRoomsLabel = 424.0f;
constexpr float kRoomY = 446.0f;
constexpr float kRoomW = 560.0f;
constexpr float kRoomH = 190.0f;
constexpr float kChannelsLabel = 690.0f;
constexpr float kChannelY = 712.0f;
constexpr float kChannelW = (kRowWidth - 2.0f * kGap) / 3.0f;
constexpr float kChannelH = 120.0f;
constexpr float kChannelGap = 18.0f;
constexpr float kLiveLabel = 58.0f; // from the end of the channels to its heading
constexpr float kLiveH = 104.0f;
constexpr float kLiveStep = kLiveH + 12.0f;
constexpr float kLiveHead = 58.0f; // where the heading stops when the page moves up: just clear of the channels
constexpr float kLiveView = 8.0f * kLiveStep; // eight messages under it
constexpr float kLiveEnd = kLiveHead + 22.0f + kLiveView; // the hints are below
constexpr float kHold = 0.4f; // seconds, to see that another message has the focus

// A message in one line, as in the channel's card; attachments and stickers by name.
std::string one_line(const discord::Message &m, std::vector<discord::Emoji> *emojis = nullptr)
{
    std::string line = !m.content.empty()       ? (emojis ? m.content : discord::plain_text(m))
                       : !m.stickers.empty()    ? Tf("sent a sticker: {0}", {m.stickers.front().name})
                       : !m.attachments.empty() ? std::string(T("sent an attachment"))
                                                : std::string();
    if (emojis)
        *emojis = m.emojis;
    std::replace(line.begin(), line.end(), '\n', ' ');
    return line;
}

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
    if (zone_ == kLive) // the page starts at its top
        zone_ = kChannels;
    index_[kLive] = 0;
    page_.snap(0.0f);
    hold_ = 0.0f;
    focus_ = {};
    fresh_ = true;
    guild_id_ = guild_id;
}

Server::View Server::view(const discord::Snapshot &s) const
{
    View v;
    for (const discord::Guild &guild : s.guilds)
        if (guild.id == guild_id_)
            v.guild = &guild;
    if (!v.guild)
        return v;
    const discord::Guild &g = *v.guild;
    for (const discord::Channel &c : g.channels)
        if (c.kind != discord::ChannelKind::voice)
            v.channels.push_back(&c);
    std::stable_sort(v.channels.begin(), v.channels.end(), [](auto *a, auto *b) { return a->last_ms > b->last_ms; });
    for (const discord::Room &r : g.rooms)
        v.rooms.push_back(&r);
    std::stable_sort(v.rooms.begin(), v.rooms.end(), [](auto *a, auto *b) { return a->member_count > b->member_count; });

    Card voice;
    for (const discord::Room &room : g.rooms)
    {
        const auto seats = s.seats.find(room.id);
        if (seats == s.seats.end() || (s.voice.active() && s.voice.channel_id == room.id)) // the pill has our own room
            continue;
        std::vector<const discord::User *> people;
        for (const discord::VoiceSeat &seat : seats->second)
            if (const discord::User *u = discord::find_user(s, seat.user_id); u && u->is_friend && u->id != s.me.id)
                people.push_back(u);
        if (people.size() > voice.people.size())
            voice = {&room, std::move(people)};
    }
    if (voice.room)
        v.now.push_back(std::move(voice));
    const auto channel_of = [&](const std::string &id) {
        const auto it = std::find_if(g.channels.begin(), g.channels.end(), [&](const auto &c) { return c.id == id; });
        return it == g.channels.end() ? nullptr : &*it;
    };
    Card mention;
    for (const discord::Mention &m : s.mentions)
        if (const discord::Channel *c = m.unread ? channel_of(m.channel_id) : nullptr;
            c && (!mention.mention || m.time_ms > mention.mention->time_ms))
            mention.mention = &m, mention.channel = c;
    if (mention.channel)
        v.now.push_back(std::move(mention));

    // The latest messages: loaded channels from their history, the others from what came in meanwhile.
    for (const discord::Channel *c : v.channels)
        if (const auto it = s.messages.find(c->id); it != s.messages.end() && it->second)
        {
            const std::vector<discord::Message> &ms = *it->second;
            for (std::size_t i = ms.size(), n = 0; i > 0 && n < discord::kLiveMessages; --i)
                if (const discord::Message &m = ms[i - 1]; !m.pending && !m.failed)
                    v.live.push_back({&m, nullptr, c}), ++n;
        }
    if (const auto it = s.live.find(g.id); it != s.live.end() && it->second)
        for (const discord::Message &m : *it->second)
            if (const auto c = std::find_if(v.channels.begin(), v.channels.end(), [&](auto *x) { return x->id == m.channel_id; });
                c != v.channels.end() && !s.messages.count(m.channel_id))
                v.live.push_back({&m, nullptr, *c});
    for (const discord::Mention &m : s.mentions)
        if (const discord::Channel *c = channel_of(m.channel_id); c && c->kind != discord::ChannelKind::voice)
            v.live.push_back({nullptr, &m, c});
    std::stable_sort(v.live.begin(), v.live.end(), [](const Line &a, const Line &b) {
        return a.time() != b.time() ? a.time() > b.time() : a.id() > b.id();
    });
    // A mention that is also among the messages: the message says more, and came first. It stays a
    // mention: the message itself only knows those by name, not of a role or everyone.
    for (std::size_t i = 1; i < v.live.size(); ++i)
        if (v.live[i].id() == v.live[i - 1].id() && !v.live[i - 1].mention)
            v.live[i - 1].mention = v.live[i].mention;
    v.live.erase(std::unique(v.live.begin(), v.live.end(), [](const Line &a, const Line &b) { return a.id() == b.id(); }),
                 v.live.end());
    if (v.live.size() > discord::kLiveMessages)
        v.live.resize(discord::kLiveMessages);
    return v;
}

int Server::View::count(int zone) const
{
    return static_cast<int>(zone == kNow     ? now.size()
                            : zone == kRooms ? rooms.size()
                            : zone == kLive  ? live.size()
                                             : channels.size());
}

int Server::View::lines(int zone) const
{
    if (zone == kLive) // one column
        return std::max(1, count(zone));
    if (zone != kChannels)
        return 1;
    return std::clamp((count(zone) + 2) / 3, 1, now.empty() ? 3 : 2); // three fit side by side
}

std::string Server::View::id(int zone, int index) const
{
    if (index < 0 || index >= count(zone))
        return {};
    const std::size_t at = static_cast<std::size_t>(index);
    if (zone == kNow)
        return now[at].room ? now[at].room->id : now[at].mention->message_id;
    return zone == kRooms ? rooms[at]->id : zone == kLive ? live[at].id() : channels[at]->id;
}

float Server::View::live_top() const
{
    return kChannelY + static_cast<float>(lines(kChannels)) * (kChannelH + kChannelGap) - kChannelGap + kLiveLabel + 22.0f;
}

Rect Server::item_rect(const View &v, int zone, int index, float up) const
{
    if (zone == kNow)
        return {kBanner.x + kInset + static_cast<float>(index) * (kNowW + kGap), kNowY, kNowW, kNowH};
    if (zone == kLive)
        return {kMargin, v.live_top() - up + static_cast<float>(index) * kLiveStep - scroll_[kLive].value, kRowWidth, kLiveH};
    const int lines = v.lines(zone);
    const float w = zone == kRooms ? kRoomW : kChannelW;
    const float x = kMargin + static_cast<float>(index / lines) * (w + kGap) - scroll_[static_cast<std::size_t>(zone)].value;
    return zone == kRooms
               ? Rect{x, kRoomY - up, w, kRoomH}
               : Rect{x, kChannelY - up + static_cast<float>(index % lines) * (kChannelH + kChannelGap), w, kChannelH};
}

bool Server::update(const discord::Snapshot &s, const hui::InputFrame &input, float dt, hui::ui::Feedback &feedback)
{
    const View v = view(s);
    if (!v.guild || input.is_pressed(Action::back))
    {
        feedback.play(hui::audio::Cue::back);
        return false; // also when the server is gone (left, or removed)
    }
    // The rows change order while people talk: the focus stays on what it was on. When that is
    // gone, or moves in this very frame, Cross does nothing: nobody has seen the new one focused.
    hold_ = std::max(0.0f, hold_ - dt);
    bool lost = false; // what had the focus is gone
    std::array<bool, kZones> gone{}, moved{};
    for (int z = 0; z < kZones; ++z)
    {
        const std::size_t at = static_cast<std::size_t>(z);
        int found = -1;
        for (int i = 0; i < v.count(z) && found < 0; ++i)
            if (v.id(z, i) == focus_[at])
                found = i;
        gone[at] = found < 0;
        moved[at] = z != kLive && found >= 0 && found != index_[at];
        lost = lost || (z == zone_ && found < 0);
        if (z == kLive && found < 0) // deleted, or so many new ones that it fell off the list
            hold_ = kHold;
        // New messages come in above. On the newest, the focus goes on to the next newest, which
        // slides in; on an older one it stays, and so does everything on screen.
        if (z == kLive && found >= 0 && found != index_[at])
        {
            hui::tween::Spring &scroll = scroll_[at];
            const bool newest = index_[at] == 0;
            const float by = static_cast<float>(newest ? 1 : found - index_[at]) * kLiveStep;
            scroll.value += by;
            if (newest)
                found = 0, hold_ = kHold;
            else
                scroll.target += by;
        }
        index_[at] = found >= 0 ? found : std::clamp(index_[at], 0, std::max(0, v.count(z) - 1));
    }
    const bool seen = !fresh_ && input.nav == Direction::none && !lost && (zone_ != kLive || hold_ <= 0.0f);
    for (int zone : {kChannels, kRooms, kNow, kLive}) // its row is empty now: the first that is not
        if (v.count(zone_) == 0)
            zone_ = zone;
    int &index = index_[static_cast<std::size_t>(zone_)];
    const int n = v.count(zone_);

    if (input.nav == Direction::left || input.nav == Direction::right)
    {
        const int rows = v.lines(zone_);
        int next = index + (input.nav == Direction::right ? rows : -rows);
        if (next >= n && (n - 1) / rows > index / rows) // the last column is short
            next = n - 1;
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
        const int step = input.nav == Direction::up ? -1 : 1;
        const int rows = v.lines(zone_);
        int want = zone_ + step;
        while (want >= 0 && want < kZones && v.count(want) == 0)
            want += step;
        if (const int row = index % rows + step; row >= 0 && row < rows && index + step < n)
        {
            index += step;
            feedback.play(hui::audio::Cue::focus);
        }
        else if (want >= 0 && want < kZones)
        {
            zone_ = want;
            feedback.play(hui::audio::Cue::focus);
        }
        else
            feedback.play(hui::audio::Cue::error, 1.0f, 0.0f, 0.5f);
    }
    if (input.is_pressed(Action::confirm) && n > 0 && seen)
    {
        const std::size_t at = static_cast<std::size_t>(index);
        if (zone_ == kRooms || (zone_ == kNow && v.now[at].room))
            room_ = zone_ == kRooms ? v.rooms[at]->id : v.now[at].room->id;
        else
        {
            const discord::Channel *c = zone_ == kLive ? v.live[at].channel : zone_ == kNow ? v.now[at].channel : v.channels[at];
            open_ = c->id;
            message_ = zone_ == kLive ? v.live[at].id() : std::string();
        }
        feedback.play(hui::audio::Cue::open);
    }

    // All of it jumps when what had the focus is gone, and when the channels get or lose a line:
    // gliding, the focus could be out of view while Cross already works.
    const int lines_before = std::exchange(lines_, v.lines(kChannels));
    const bool jump = fresh_ || lost || lines_ != lines_before;
    const bool reset = fresh_ || lost || input.nav != Direction::none; // of what holds the message being read in its place
    // Each row scrolls to keep its focused card on screen, and back when it got shorter.
    for (int z = 0; z < kZones; ++z)
    {
        const std::size_t at = static_cast<std::size_t>(z);
        focus_[at] = v.id(z, index_[at]);
        if (z == kNow)
            continue;
        hui::tween::Spring &scroll = scroll_[at];
        const bool live = z == kLive; // it goes down, not across
        const float step = live ? kLiveStep : (z == kRooms ? kRoomW : kChannelW) + kGap;
        const float gap = live ? kLiveStep - kLiveH : kGap;
        const float window = live ? kLiveView - gap : kRowWidth;
        const int lines = live ? 1 : v.lines(z);
        const float x = static_cast<float>(index_[at] / lines) * step;
        const float all = static_cast<float>((v.count(z) + lines - 1) / lines) * step - gap;
        scroll.target = std::clamp(scroll.target, std::max(0.0f, x + step - gap - window), x);
        const float end = std::max(0.0f, all - window);
        // Old messages leave at the end: what is being read stays where it is, until the next press.
        if (!live || reset)
            scroll.target = std::min(scroll.target, end);
        if (jump || gone[at] || moved[at] || (!live && scroll.value > end))
            scroll.snap(scroll.target);
        scroll.update(dt, 16.0f);
    }
    const float quiet = v.now.empty() ? 1.0f : 0.0f;
    const bool cards = quiet < quiet_.target; // they came: they need their space at once; it only glides when they go
    quiet_.target = quiet;
    if (jump || quiet == 0.0f)
        quiet_.snap(quiet);
    quiet_.update(dt, 16.0f);
    // The page moves up for the latest messages, as far as there are messages to show.
    const float top = v.live_top() - kQuiet * quiet;
    // More of them while an older one is being read: not before the next press, or it would move.
    const float rows = std::min(static_cast<float>(v.count(kLive)) * kLiveStep, kLiveView);
    if (zone_ != kLive || index_[kLive] == 0 || reset || rows < rows_)
        rows_ = rows;
    page_.target = zone_ == kLive ? std::max(0.0f, top + rows_ - kLiveEnd) : 0.0f;
    if (jump || cards)
        page_.snap(page_.target);
    page_.update(dt, 16.0f);
    fresh_ = false;
    return true;
}

// One card on the banner: a face or sign, two lines beside it, and below what it is about.
void Server::draw_card(const discord::Snapshot &s, DrawList &list, const Card &card, const Rect &r, bool focused) const
{
    list.rounded_rect(r, 16.0f, kImageDisc.with_alpha(0.9f));
    const float cx = r.x + 50.0f, cy = r.y + 48.0f, x = r.x + 96.0f, right = r.x + r.w - 24.0f;
    std::string title, sub;
    if (card.room)
    {
        for (const discord::User *u : card.people)
            title += (title.empty() ? "" : ", ") + u->name;
        sub = card.room->name + " · " + Tn("{0} in room", "{0} in room", card.room->member_count);
        speaking_bars(list, cx, cy, 30.0f, kOnImageAccent);
        float ax = r.x + 50.0f;
        for (std::size_t i = 0; i < std::min<std::size_t>(card.people.size(), 5); ++i, ax += 50.0f)
        {
            discord::User face = *card.people[i];
            face.voice_room.clear();
            avatar(list, ink_, face, ax, r.y + 122.0f, 26.0f, false);
        }
        const char *label = T("Join");
        const float w = std::max(140.0f, ink_.fonts.semibold.measure(label, 24.0f) + 56.0f);
        const Rect join{right - w, r.y + 96.0f, w, 52.0f};
        list.rounded_rect(join, 26.0f, focused ? kAccent : kRaisedHigh);
        ui::text(list, ink_.fonts.semibold, label, join.cx(), join.cy() + 9.0f, 24.0f,
                 focused ? kOnAccent : kText, gfx::Align::center);
    }
    else
    {
        const discord::User *known = discord::find_user(s, card.mention->author_id);
        discord::User face = known ? *known : card.mention->author;
        face.voice_room.clear();
        avatar(list, ink_, face, cx, cy, 28.0f, false);
        title = face.name;
        sub = "#" + card.channel->name + " · " + ago(s.now_ms, card.mention->time_ms);
        ui::paragraph(list, ink_.fonts.regular, card.mention->content, r.x + 24.0f, r.y + 112.0f, 26.0f, r.w - 48.0f, 34.0f,
                      kOnImage, 2);
    }
    const float badge = card.channel && card.channel->unread > 0
                            ? count_badge(list, ink_, card.channel->unread, right, cy, 34.0f) + 14.0f
                            : 0.0f;
    ui::text(list, ink_.fonts.semibold, fit(ink_.fonts.semibold, title, 30.0f, right - badge - x), x, r.y + 45.0f, 30.0f,
             kOnImage);
    ui::text(list, ink_.fonts.regular, fit(ink_.fonts.regular, sub, 24.0f, right - badge - x), x, r.y + 76.0f, 24.0f,
             kOnImageDim);
    if (focused)
        focus_outline(list, r, 20.0f, 1.0f);
}

// The newest messages of all text channels, one under the other.
void Server::draw_live(const discord::Snapshot &s, DrawList &list, const View &v, float up) const
{
    if (v.live.empty())
        return;
    const float top = v.live_top() - up, page = page_.value;
    row_label(list, ink_, top - 22.0f, T("Latest messages"), std::to_string(v.live.size()));
    const float end = page + kLiveEnd; // below are the hints
    if (top >= end)
        return;
    list.push_clip({0.0f, top - 10.0f, 1920.0f, end - top + 10.0f});
    for (int i = 0; i < v.count(kLive); ++i)
    {
        const Rect r = item_rect(v, kLive, i, up);
        if (r.y + r.h < top || r.y > end)
            continue;
        const Line &at = v.live[static_cast<std::size_t>(i)];
        const discord::Message *m = at.message;
        card(list, r, 16.0f, at.mention || m->mentions_me ? kMentionTint : kRaised);
        discord::User face;
        if (const discord::User *known = discord::find_user(s, m ? m->author_id : at.mention->author_id))
            face = *known;
        else if (!m)
            face = at.mention->author;
        else
        {
            face.name = m->author_name;
            face.art = static_cast<discord::ArtIndex>(std::hash<std::string>{}(m->author_id) % discord::kAvatarArt);
        }
        if (m && face.avatar_url.empty())
            face.avatar_url = m->author_avatar_url;
        face.voice_room.clear();
        avatar(list, ink_, face, r.x + 54.0f, r.cy(), 32.0f, false);
        const float x = r.x + 106.0f, right = r.x + r.w - 24.0f;
        const std::string when = ago(s.now_ms, at.time());
        ui::text(list, ink_.fonts.regular, when, right, r.y + 44.0f, 22.0f, kDim, gfx::Align::right);
        const float room = right - ink_.fonts.regular.measure(when, 22.0f) - 24.0f - x;
        const std::string name = fit(ink_.fonts.semibold, face.name, 28.0f, room * 0.5f);
        ui::text(list, ink_.fonts.semibold, name, x, r.y + 44.0f, 28.0f, kText);
        const float used = ink_.fonts.semibold.measure(name, 28.0f) + 16.0f;
        ui::text(list, ink_.fonts.regular,
                 fit(ink_.fonts.regular, "#" + at.channel->name, 24.0f, room - used),
                 x + used, r.y + 44.0f, 24.0f, kDim);
        std::vector<discord::Emoji> emojis;
        std::string line = m ? one_line(*m, &emojis) : at.mention->content;
        std::replace(line.begin(), line.end(), '\n', ' ');
        std::size_t next = 0;
        draw_marked(list, ink_, ink_.fonts.regular, fit(ink_.fonts.regular, line, 28.0f, right - x), x, r.y + 82.0f, 28.0f,
                    kTextSoft, emojis, next);
        if (zone_ == kLive && index_[kLive] == i)
            focus_outline(list, r, 20.0f, 1.0f);
    }
    list.pop_clip();
}

void Server::draw(const discord::Snapshot &s, DrawList &list) const
{
    const View v = view(s);
    const discord::Guild *g = v.guild;
    if (!g)
        return;
    const float quiet = fresh_ ? (v.now.empty() ? 1.0f : 0.0f) : quiet_.value;
    const float up = kQuiet * quiet;
    const Rect banner{kBanner.x, kBanner.y, kBanner.w, kBanner.h - up};
    const float icy = kIconCy + 14.0f * quiet; // in the middle of a low one
    const float page = page_.value;
    list.push_transform(1.0f, 0.0f, 0.0f, 0.0f, -page);
    const auto hidden = [&](const Rect &r) { return r.x > 1920.0f || r.x + r.w < 0.0f || r.y + r.h < page; };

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

    // Who it is, on the banner.
    const float icx = kBanner.x + kInset + kIconR;
    const float tx = icx + kIconR + 26.0f;
    std::string sub = Tn("{0} member", "{0} members", g->members, compact(g->members));
    if (g->unread > 0)
        sub += " · " + Tn("{0} mention", "{0} mentions", g->unread);
    text_veil(list, banner, kCardRadius,
              std::min(banner.w, tx - banner.x + std::max(ink_.fonts.display.measure(g->name, 54.0f),
                                                            ink_.fonts.regular.measure(sub, 26.0f))));
    const float title_w = kRight - kInset - voice_dock(list, ink_, s, icy - 32.0f, 64.0f, kRight - kInset) - 24.0f - tx;
    art_circle(list, ink_, g->art, initial(g->name), icx, icy, kIconR, g->icon_url);
    list.ring(icx, icy, kIconR + 3.0f, 3.0f, kImageDisc);
    ui::text(list, ink_.fonts.display, fit(ink_.fonts.display, g->name, 54.0f, title_w), tx, icy + 4.0f, 54.0f, kOnImage);
    ui::text(list, ink_.fonts.regular, sub, tx, icy + 42.0f, 26.0f, kOnImageDim);
    for (int i = 0; i < v.count(kNow); ++i)
        draw_card(s, list, v.now[static_cast<std::size_t>(i)], item_rect(v, kNow, i, up), zone_ == kNow && index_[kNow] == i);

    // Voice rooms.
    if (kRoomsLabel - up > page)
        row_label(list, ink_, kRoomsLabel - up, T("Voice rooms"), std::to_string(g->rooms.size()));
    if (g->rooms.empty())
        empty_note(list, ink_, {kMargin, kRoomY - up, kRowWidth, kRoomH}, T("No voice rooms you can see"),
                   T("Rooms you can join show up here."));
    const std::vector<const discord::Room *> &rs = v.rooms;
    std::vector<discord::ArtIndex> shown; // many rooms share pieces: never two of the five in view
    for (int i = 0; i < static_cast<int>(rs.size()); ++i)
    {
        shown.push_back(discord::next_picture(rs[static_cast<std::size_t>(i)]->art, shown, 4, g->art));
        const Rect r = item_rect(v, kRooms, i, up);
        if (hidden(r))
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
    const std::vector<const discord::Channel *> &chans = v.channels;
    if (kChannelsLabel - up > page)
        row_label(list, ink_, kChannelsLabel - up, T("Text channels"), std::to_string(chans.size()));
    for (int i = 0; i < static_cast<int>(chans.size()); ++i)
    {
        const Rect r = item_rect(v, kChannels, i, up);
        if (hidden(r))
            continue;
        const discord::Channel &c = *chans[static_cast<std::size_t>(i)];
        card(list, r, 16.0f, c.mentioned ? kMentionTint : kRaised);
        const float icx = r.x + 52.0f, icy = r.cy();
        list.circle(icx, icy, 30.0f, c.mentioned ? kMentionDisc : kRaisedHigh);
        ui::text(list, ink_.fonts.semibold, c.mentioned ? "@" : "#", icx, icy + 13.0f, 36.0f, c.mentioned ? kAccentInk : kText,
                 gfx::Align::center);
        const float x = r.x + 98.0f;
        const std::string when = c.last_ms > 0 ? ago(s.now_ms, c.last_ms) : std::string();
        const float when_w = ink_.fonts.regular.measure(when, 22.0f);
        ui::text(list, ink_.fonts.regular, when, r.x + r.w - 20.0f, r.y + 46.0f, 22.0f, kDim, gfx::Align::right);
        ui::text(list, ink_.fonts.semibold, fit(ink_.fonts.semibold, c.name, 27.0f, r.w - 98.0f - when_w - 32.0f), x,
                 r.y + 47.0f, 27.0f, c.has_unread || c.mentioned ? kText : kDim);
        // The last line when its history is loaded, else what the channel is for.
        std::string line = c.topic.empty() ? c.category : c.topic;
        if (const auto it = s.messages.find(c.id); it != s.messages.end() && it->second && !it->second->empty())
        {
            const discord::Message &m = it->second->back();
            const discord::User *u = discord::find_user(s, m.author_id);
            line = (u ? u->name : m.author_name) + ": " + one_line(m);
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
        ui::text(list, ink_.fonts.regular, fit(ink_.fonts.regular, line, 25.0f, r.w - 98.0f - 20.0f - badge_w), x,
                 r.y + 91.0f, 25.0f, kTextSoft);
        if (zone_ == kChannels && index_[kChannels] == i)
            focus_outline(list, r, 20.0f, 1.0f);
    }
    draw_live(s, list, v, up);
    list.pop_transform();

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
