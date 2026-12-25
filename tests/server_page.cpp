// SPDX-License-Identifier: AGPL-3.0-or-later
// A server's page while its rows change under the focus: Cross only ever acts on what was
// drawn focused, and never joins a room or opens a channel that took its place.
#ifndef _GLIBCXX_ASSERTIONS
#define _GLIBCXX_ASSERTIONS 1
#endif
#include <cassert>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <utility>

#include "discord/sample.hpp"
#define private public // where a card is drawn
#include "../app/src/screens/server.cpp"
#undef private

using hui::Action;
using hui::Direction;

namespace
{
struct Page
{
    discord::Snapshot s = discord::sample_snapshot();
    hui::app::ArtSet art;
    hui::ui::Fonts fonts{};
    screens::Ink ink{fonts, art};
    screens::Server server{ink};
    hui::ui::Feedback feedback;

    Page()
    {
        server.open("nightshift");
        press();
    }
    void press(Direction nav = Direction::none, bool cross = false)
    {
        hui::InputFrame input;
        input.nav = nav;
        input.pressed = cross ? hui::action_bit(Action::confirm) : 0;
        assert(server.update(s, input, 1.0f / 60.0f, feedback));
    }
    std::string cross() // "#channel", "room" or "" when nothing happened
    {
        press(Direction::none, true);
        if (const auto room = server.take_room())
            return *room;
        const auto channel = server.take_open();
        return channel ? "#" + *channel : "";
    }
    discord::Guild &guild() { return s.guilds[0]; }
    void fill(int more) // channels m0, m1, ... after the first
    {
        const discord::Channel one = guild().channels[0];
        guild().channels.resize(1);
        for (int i = 0; i < more; ++i)
        {
            guild().channels.push_back(one);
            guild().channels.back().id = "m" + std::to_string(i);
        }
    }
    bool in_view() const // the focused card, as this frame draws it
    {
        const int zone = server.zone_;
        const auto r = server.item_rect(server.view(s), zone, server.index_[static_cast<std::size_t>(zone)],
                                        screens::kQuiet * server.quiet_.value);
        const float y = r.y - server.page_.value; // above the hints
        return r.x >= 0.0f && r.x + r.w <= 1920.0f && y >= 0.0f && y + r.h <= screens::kLiveEnd;
    }
    std::string focused() const { return server.focus_[static_cast<std::size_t>(server.zone_)]; }
    float live_y(const std::string &id) const // of a message of the latest messages, on screen
    {
        const auto v = server.view(s);
        for (int i = 0; i < v.count(screens::Server::kLive); ++i)
            if (v.id(screens::Server::kLive, i) == id)
                return server.item_rect(v, screens::Server::kLive, i, screens::kQuiet * server.quiet_.value).y - server.page_.value;
        return -1.0f;
    }
    void say(const char *channel, const std::string &id) // somebody writes
    {
        discord::Message m = s.messages["general"]->front();
        m.id = id;
        m.channel_id = channel;
        m.time_ms = ++last;
        if (s.messages.count(channel))
            discord::edit_messages(s, channel).push_back(m);
        else
            discord::edit_list(s.live["nightshift"]).push_back(m);
    }
    std::int64_t last = s.now_ms;
    void rest(int frames = 120)
    {
        while (frames-- > 0)
            press();
    }
};
} // namespace

int main()
{
    {
        Page p; // newest first: gamenight, general, clips, announcements, builds in two lines
        assert(p.cross() == "#gamenight");
        p.press(Direction::down);
        assert(p.cross() == "#general");
        p.press(Direction::right);
        p.press(Direction::right); // the last column is short: its only card
        assert(p.cross() == "#builds");
        // Somebody writes in builds: it moves to the front, and the focus with it.
        p.guild().channels[4].last_ms = p.s.now_ms;
        assert(p.cross() == "#builds");
        p.press(Direction::down);
        assert(p.cross() == "#gamenight");
        // The focused channel goes in the frame Cross is pressed.
        std::erase_if(p.guild().channels, [](const auto &c) { return c.id == "gamenight"; });
        assert(p.cross().empty());
        assert(!p.cross().empty()); // now it has been seen
    }
    {
        Page p;
        p.press(Direction::up);
        assert(p.cross() == "raid");
        p.press(Direction::up); // the cards: Rin and Zed in the lounge, then Mira's mention
        assert(p.cross() == "lounge");
        p.press(Direction::right);
        assert(p.cross() == "#gamenight");
        // The friends leave, and come back: the focus stays on the mention.
        const auto seats = p.s.seats["lounge"];
        p.s.seats["lounge"].clear();
        assert(p.cross() == "#gamenight");
        p.s.seats["lounge"] = seats;
        assert(p.cross() == "#gamenight");
        // The mention is read elsewhere: Cross must not join the friends' room instead.
        for (discord::Mention &m : p.s.mentions)
            m.unread = false;
        assert(p.cross().empty());
        assert(p.cross() == "lounge");
        // Both gone: back to the channels, and again not in the same frame.
        p.s.seats["lounge"].clear();
        assert(p.cross().empty());
        assert(p.cross()[0] == '#');
    }
    {
        Page p; // a direction and Cross in one frame: only the direction counts
        p.press(Direction::up, true);
        assert(!p.server.take_room() && !p.server.take_open());
        assert(p.cross() == "raid");
    }
    {
        Page p; // a long row that gets short, from far to the right and from another row
        const discord::Channel one = p.guild().channels[0];
        for (int i = 0; i < 60; ++i)
        {
            p.guild().channels.push_back(one);
            p.guild().channels.back().id = "more" + std::to_string(i);
        }
        for (int i = 0; i < 40; ++i)
            p.press(Direction::right);
        p.press(Direction::up);
        p.press(Direction::up);
        p.guild().channels.resize(1);
        p.press(Direction::down);
        p.press(Direction::down);
        assert(p.cross() == "#announcements");
        p.guild().channels.clear();
        p.guild().rooms.clear();
        assert(p.cross().empty());
        p.press(Direction::down);
        p.press(Direction::left);
        assert(p.cross().empty());
    }
    for (const int left : {0, 1, 5, 11, 12, 13, 20, 30, 45})
        for (const int wait : {0, 3, 120}) // frames: the row still glides, or stands
        {
            Page p; // many channels go at once: what has the focus then is in view before Cross works
            p.fill(60);
            for (int i = 0; i < 25; ++i)
                p.press(Direction::right);
            for (int i = 0; i < wait; ++i)
                p.press();
            const std::string before = p.cross();
            std::erase_if(p.guild().channels, [&](const auto &c) { return "#" + c.id == before; });
            p.guild().channels.resize(static_cast<std::size_t>(1 + left));
            assert(p.cross().empty());
            assert(p.in_view());
            assert(!p.cross().empty());
        }
    {
        Page p; // the latest messages: loaded channels and those that only had news, newest first
        p.say("clips", "c1");
        p.say("elsewhere", "x1"); // a thread or a room's chat: nothing to open
        p.rest();
        p.press(Direction::down);
        p.press(Direction::down);
        assert(p.server.zone_ == screens::Server::kLive && p.focused() == "c1");
        p.rest();
        assert(p.in_view());
        assert(p.cross() == "#clips" && p.server.message() == "c1");
        p.press(Direction::down);
        assert(p.cross() == "#gamenight" && p.server.message() == "n3");
        // Mentions are in it too, once each.
        {
            const auto v = p.server.view(p.s);
            int same = 0, clip = 0;
            p.s.mentions.push_back(p.s.mentions[0]);
            p.s.mentions.back().message_id = "n3"; // also among the messages
            p.s.mentions.back().time_ms = p.s.messages["gamenight"]->back().time_ms;
            for (const auto &line : p.server.view(p.s).live)
                assert(line.id() != "n3" || (line.message && line.mention)), // still drawn as a mention
                same += line.id() == "n3", clip += line.id() == "m2" && line.channel->id == "clips";
            assert(same == 1 && clip == 1 && p.server.view(p.s).live.size() == v.live.size());
            p.s.mentions.pop_back();
        }
        // On an older message: news do not move it, nor what Cross does.
        p.rest();
        for (int i = 0; i < 3; ++i)
            p.say("clips", "c2" + std::to_string(i));
        p.press();
        assert(p.focused() == "n3");
        p.rest();
        assert(p.in_view() && p.cross() == "#gamenight");
        // On the newest: the focus goes along, and Cross waits until that can be seen.
        for (int i = 0; i < 4; ++i)
            p.press(Direction::up);
        assert(p.focused() == "c22");
        p.rest();
        p.say("general", "g9");
        assert(p.cross().empty() && p.focused() == "g9");
        assert(p.cross().empty());
        p.rest(30);
        assert(p.in_view());
        assert(p.cross() == "#general" && p.server.message() == "g9");
        // It is deleted: the next one has the focus, not in the same frame.
        discord::edit_messages(p.s, "general").pop_back();
        assert(p.cross().empty() && p.in_view());
        p.rest(30);
        assert(p.cross() == "#clips");
        // Up again, to the channels.
        p.press(Direction::up);
        assert(p.server.zone_ == screens::Server::kChannels);
        p.rest();
        assert(p.server.page_.value < 1.0f && p.in_view());
    }
    {
        Page p; // a busy server: a page full, then the oldest leave
        for (int i = 0; i < 70; ++i)
            p.say("clips", "b" + std::to_string(i));
        p.press();
        assert(p.server.view(p.s).count(screens::Server::kLive) == static_cast<int>(discord::kLiveMessages));
        p.press(Direction::down);
        p.press(Direction::down);
        for (int i = 0; i < 20; ++i)
            p.press(Direction::down);
        p.rest();
        assert(p.focused() == "b49" && p.in_view());
        const float y = p.live_y("b49");
        for (int i = 70; i < 75; ++i) // the ones above it change nothing on screen
        {
            p.say("clips", "b" + std::to_string(i));
            p.press();
            assert(p.focused() == "b49" && std::abs(p.live_y("b49") - y) < 0.5f);
        }
        for (int i = 75; i < 130; ++i)
            p.say("clips", "b" + std::to_string(i));
        assert(p.cross().empty() && p.in_view()); // it fell off the end
        // At the very end, the focus on the topmost row: news still move nothing.
        p.rest();
        for (int i = 0; i < 60; ++i)
            p.press(Direction::down);
        for (int i = 0; i < 7; ++i)
            p.press(Direction::up);
        p.rest();
        const std::string top = p.focused();
        const float top_y = p.live_y(top);
        p.say("clips", "b130");
        p.press();
        assert(p.focused() == top && std::abs(p.live_y(top) - top_y) < 0.5f && p.in_view());
        // On the newest, and more news at once than the list holds: Cross waits.
        for (int i = 0; i < 60 && p.server.index_[screens::Server::kLive] > 0; ++i)
            p.press(Direction::up);
        assert(p.server.zone_ == screens::Server::kLive && p.focused() == "b130");
        p.rest();
        for (int i = 131; i < 200; ++i)
            p.say("clips", "b" + std::to_string(i));
        assert(p.cross().empty() && p.cross().empty() && p.in_view());
        p.rest(30);
        assert(p.cross() == "#clips");
        // The histories go (events were missed): the focus goes to a row that is in view at once.
        p.s.messages.clear();
        p.s.live.clear();
        p.s.mentions.clear();
        assert(p.cross().empty() && p.in_view());
        assert(p.cross()[0] == '#');
    }
    {
        Page p; // back from a chat in which the focused channel became the newest
        p.fill(40);
        for (int i = 0; i < 12; ++i)
            p.press(Direction::right);
        p.rest();
        const std::string far = p.focused();
        for (discord::Channel &c : p.guild().channels)
            if (c.id == far)
                c.last_ms = p.s.now_ms + 1;
        p.server.away();
        assert(p.cross().empty() && p.focused() == far && p.in_view());
        assert(p.cross() == "#" + far);
        // Its channel goes with the banner's cards, and they come back at once: a line more, a line less.
        const auto seats = p.s.seats;
        const auto mentions = p.s.mentions;
        for (int i = 0; i < 12; ++i)
            p.press(Direction::right);
        p.rest();
        std::erase_if(p.guild().channels, [&](const auto &c) { return c.id == p.focused(); });
        p.s.seats.clear();
        p.s.mentions.clear();
        assert(p.cross().empty() && p.in_view());
        p.s.seats = seats;
        p.s.mentions = mentions;
        p.press();
        assert(p.in_view());
    }
    for (const auto &[down, cards] : {std::pair{4, true}, {4, false}, {7, true}, {7, false}, {20, true}, {20, false}})
    {
        Page p; // the banner's cards go or come while the latest messages has the focus
        const auto seats = p.s.seats;
        const auto mentions = p.s.mentions;
        const auto set = [&](bool on) {
            p.s.seats = on ? seats : decltype(p.s.seats){};
            p.s.mentions = on ? mentions : decltype(p.s.mentions){};
        };
        p.fill(9);
        for (int i = 0; i < 30; ++i)
            p.say("m0", "b" + std::to_string(i));
        set(cards);
        p.rest();
        for (int i = 0; i < 6; ++i)
            p.press(Direction::down);
        assert(p.server.zone_ == screens::Server::kLive);
        for (int i = p.server.index_[screens::Server::kLive]; i < down; ++i)
            p.press(Direction::down);
        p.rest();
        set(!cards);
        for (int i = 0; i < 60; ++i)
        {
            p.press();
            assert(p.in_view());
        }
    }
    {
        Page p; // the cards go with the focus on them: the channel that gets it is in view, on its third line too
        p.fill(9);
        p.press(Direction::down);
        p.press(Direction::down);
        p.rest();
        p.server.index_[screens::Server::kChannels] = 2;
        p.server.focus_[screens::Server::kChannels] = p.server.view(p.s).id(screens::Server::kChannels, 2);
        p.server.zone_ = screens::Server::kNow;
        p.press();
        p.s.seats.clear();
        p.s.mentions.clear();
        assert(p.cross().empty() && p.server.zone_ == screens::Server::kChannels && p.in_view());
    }
    {
        Page p; // the focused channel becomes the newest, from far to the right: in view at once
        p.fill(40);
        for (int i = 0; i < 12; ++i)
            p.press(Direction::right);
        p.rest();
        const std::string far = p.focused();
        for (discord::Channel &c : p.guild().channels)
            if (c.id == far)
                c.last_ms = p.s.now_ms + 1;
        p.press();
        assert(p.focused() == far && p.in_view() && p.cross() == "#" + far);
    }
    {
        Page p; // two messages, the older one is being read: news move nothing, also while they fill the page
        const auto mentions = p.s.mentions;
        const discord::Channel general = *std::find_if(p.guild().channels.begin(), p.guild().channels.end(), [](auto &c) { return c.id == "general"; });
        p.guild().channels[0] = general;
        p.fill(6);
        p.s.seats.clear();
        p.s.messages.erase("gamenight");
        p.s.messages.erase("clips");
        p.s.mentions.clear();
        p.s.messages["general"] = std::make_shared<std::vector<discord::Message>>(1, p.s.messages["general"]->front());
        p.say("general", "s0");
        p.rest();
        for (int i = 0; i < 6 && p.server.zone_ != screens::Server::kLive; ++i)
            p.press(Direction::down);
        p.press(Direction::down);
        p.rest();
        const std::string old = p.focused();
        assert(p.server.zone_ == screens::Server::kLive && p.server.index_[screens::Server::kLive] == 1);
        const float y = p.live_y(old);
        const auto still = [&] {
            for (int i = 0; i < 60; ++i)
            {
                p.press();
                assert(p.focused() == old && std::abs(p.live_y(old) - y) < 0.5f);
            }
        };
        for (int i = 1; i < 4; ++i)
            p.say("general", "s" + std::to_string(i)), still();
        // A mention comes: its card takes a line of the channels.
        assert(p.server.lines_ == 3 && p.server.view(p.s).now.empty());
        p.s.mentions = mentions;
        p.s.mentions.resize(1);
        p.s.mentions[0].channel_id = "general";
        p.s.mentions[0].message_id = "s9";
        p.s.mentions[0].time_ms = ++p.last;
        p.s.mentions[0].unread = true;
        still();
        assert(p.server.lines_ == 2);
        p.press(Direction::up); // the page makes room for them, down to the newest
        p.rest();
        assert(p.in_view() && p.server.scroll_[screens::Server::kLive].value < 0.5f);
        for (int i = 0; i < 4; ++i)
            p.press(Direction::up);
        p.rest();
        assert(p.focused() == "s9" && p.in_view());
    }
    std::puts("server page: ok");
}
