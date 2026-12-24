// ps5-discord - A server's own page: its banner, voice rooms and text channels.
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "core/tween.hpp"
#include "screens/draw.hpp"

namespace screens
{

class Server
{
  public:
    explicit Server(const Ink &ink) : ink_(ink) {}

    void open(const std::string &guild_id);
    const std::string &guild() const
    {
        return guild_id_;
    }
    // Returns false when the screen asks to be left (Circle).
    bool update(const discord::Snapshot &snapshot, const hui::InputFrame &input, float dt, hui::ui::Feedback &feedback);
    void draw(const discord::Snapshot &snapshot, DrawList &list) const;
    // The channel Cross picked during the last update, once.
    std::optional<std::string> take_open()
    {
        std::optional<std::string> out = std::move(open_);
        open_.reset();
        return out;
    }
    // The voice room Cross picked during the last update, once (the app joins it).
    std::optional<std::string> take_room()
    {
        std::optional<std::string> out = std::move(room_);
        room_.reset();
        return out;
    }

  private:
    enum Zone : int
    {
        kNow, // the cards on the banner
        kRooms,
        kChannels,
        kZones,
    };
    // What is worth a look right now: friends in a voice room, the latest unread mention.
    struct Card
    {
        const discord::Room *room = nullptr; // Cross joins it
        std::vector<const discord::User *> people; // the friends in it
        const discord::Mention *mention = nullptr;
        const discord::Channel *channel = nullptr; // Cross opens it
    };
    // The page's three rows, sorted, once a frame.
    struct View
    {
        const discord::Guild *guild = nullptr; // null: we are no longer on it
        std::vector<Card> now; // empty in a quiet server: its banner is lower
        std::vector<const discord::Room *> rooms;       // with people in them first
        std::vector<const discord::Channel *> channels; // by latest activity: where people are talking comes first

        int count(int zone) const;
        int lines(int zone) const; // how many rows of cards a zone has
        std::string id(int zone, int index) const;
    };
    View view(const discord::Snapshot &snapshot) const;
    void draw_card(const discord::Snapshot &snapshot, DrawList &list, const Card &card, const Rect &r, bool focused) const;
    Rect item_rect(const View &v, int zone, int index, float up) const; // on screen, scroll applied

    const Ink &ink_;
    std::string guild_id_;
    int zone_ = kChannels;
    std::array<int, kZones> index_{};
    std::array<std::string, kZones> focus_{}; // what index_ stands on: the rows change order under it
    std::array<hui::tween::Spring, kZones> scroll_{};
    hui::tween::Spring quiet_; // 0 a full banner, 1 the low one
    bool fresh_ = true;        // just opened: nothing glides yet
    std::optional<std::string> open_;
    std::optional<std::string> room_;
};

} // namespace screens
