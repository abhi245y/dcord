// SPDX-License-Identifier: AGPL-3.0-or-later
// A server's page while its rows change under the focus: Cross only ever acts on what was
// drawn focused, and never joins a room or opens a channel that took its place.
#ifndef _GLIBCXX_ASSERTIONS
#define _GLIBCXX_ASSERTIONS 1
#endif
#include <cassert>
#include <cstdio>
#include <sstream>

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
        const auto r = server.item_rect(server.view(s), zone, server.index_[static_cast<std::size_t>(zone)], 0.0f);
        return r.x >= 0.0f && r.x + r.w <= 1920.0f;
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
    std::puts("server page: ok");
}
