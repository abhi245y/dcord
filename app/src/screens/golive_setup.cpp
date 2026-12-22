// SPDX-License-Identifier: AGPL-3.0-or-later
#include "screens/golive_setup.hpp"

#include "screens/style.hpp"
#include "ui/glyphs.hpp"

namespace screens
{
namespace
{
using namespace style;
using Page = discord::SetupPage;
using Step = discord::SetupStep;
using hui::gfx::Align;
namespace ui = hui::ui;

// These menu labels have not yet been checked on a console.
constexpr struct
{
    const char *add, *offline, *restart, *remote, *enable, *switch_user;
} menus = {"PS > Profile > Switch User > Add User", "Get Started > Skip and Play Offline",
           "PS > Power > Restart PS5", "Settings > System > Remote Play", "Enable Remote Play",
           "PS > Profile > Switch User"};

constexpr float left = 624.0f, width = 1192.0f;

struct Buttons
{
    const char *first = nullptr, *second = nullptr;
};

Buttons buttons(Page page, bool confirm)
{
    if (confirm) return {"Cancel", "Activate"};
    switch (page)
    {
    case Page::activate: return {"Activate"};
    case Page::failed: return {"Try again"};
    case Page::pair: return {"Pair"};
    case Page::pair_failed: return {"Try again", "Enter PIN"};
    default: return {};
    }
}

void rail(DrawList &list, const Ink &ink, Step step, bool restart)
{
    if (step == Step::none) return;
    int number = 0;
    for (auto row : {Step::create, Step::activate, Step::restart, Step::pair})
    {
        if (row == Step::restart && !restart) continue;
        const Rect box{104, 228 + 100.0f * number++, 460, 100};
        const bool current = step == row;
        if (current)
            list.rounded_rect(box, kCardRadius, kRaised);
        const float x = box.x + 48, y = box.cy();
        if (row < step)
        {
            list.line(x - 12, y, x - 4, y + 8, 4, kDim);
            list.line(x - 4, y + 8, x + 13, y - 9, 4, kDim);
        }
        else
        {
            list.circle(x, y, 24, current ? Color::rgb(0xffffff) : kRaisedHigh);
            ui::text(list, ink.fonts.semibold, std::to_string(number), x, y + 9, 26,
                     current ? kGround : kDim, Align::center);
        }
        ui::text(list, current ? ink.fonts.semibold : ink.fonts.regular,
                 discord::kSetupSteps[static_cast<int>(row)], box.x + 94, y + 10, 30, current ? kText : kDim);
    }
}
} // namespace

void GoLiveSetup::enter(const discord::Snapshot &s, bool restarted)
{
    page_ = discord::setup_page(s);
    target_ = s.voice.rp_dummy.id;
    // Hidden only from users who were already activated when they came here.
    show_restart_ = restarted || s.voice.rp_dummy.restart_needed || !s.voice.rp_dummy.activated;
    locked_ = discord::setup_lock(s.voice) != nullptr;
    pair_sent_ = confirm_ = entering_pin_ = false;
    enable_sent_ = s.remoteplay_enabling;
    enabling_ = enable_sent_ || (!locked_ && s.voice.rp_dummy.remote_play == "off");
    focus_ = 0;
}

GoLiveSetup::Action GoLiveSetup::update(const discord::Snapshot &s, const hui::InputFrame &input,
                                       ui::Feedback &feedback, std::vector<discord::Request> &requests)
{
    const auto &d = s.voice.rp_dummy;
    auto next = discord::setup_page(s);
    if (pair_sent_ && s.voice_seq == pair_poll_ && (next == Page::pair || next == Page::pair_failed))
        next = Page::pairing; // do not retry against the snapshot that sent the request
    else
        pair_sent_ = false;
    if (next == Page::ready) return Action::back;
    const bool locked = discord::setup_lock(s.voice) != nullptr;
    const bool changed = next != page_ || target_ != d.id || locked != locked_;
    if (changed)
    {
        if (next != page_) enable_sent_ = false;
        page_ = next;
        target_ = d.id;
        locked_ = locked;
        confirm_ = entering_pin_ = false;
        focus_ = 0;
    }
    show_restart_ |= d.restart_needed;
    if (page_ == Page::activating) return Action::none;
    if (input.is_pressed(hui::Action::back))
    {
        feedback.play(hui::audio::Cue::back);
        if (!confirm_ && !entering_pin_) return d.in_front ? Action::close : Action::back;
        confirm_ = entering_pin_ = false;
        focus_ = 0;
        return Action::none;
    }
    if (page_ == Page::remote_play)
    {
        enabling_ = s.remoteplay_enabling;
        enable_sent_ |= enabling_;
        if (!locked && !enable_sent_ && d.remote_play == "off")
        {
            discord::Request request;
            request.kind = discord::Request::Kind::remoteplay_enable;
            requests.push_back(request);
            enabling_ = enable_sent_ = true; // Show progress before the next client snapshot.
        }
        return Action::none;
    }
    // The press belongs to the previous page, including an expired confirmation or PIN.
    if (changed || locked) return Action::none;
    if (entering_pin_)
    {
        if (!pin_.update(input, feedback, target_, requests)) return Action::none;
        entering_pin_ = false;
    }
    else
    {
        const Buttons b = buttons(page_, confirm_);
        if (!b.first) return Action::none;
        const int old = focus_;
        if (input.nav == hui::Direction::left) focus_ = 0;
        if (input.nav == hui::Direction::right && b.second) focus_ = 1;
        if (old != focus_) feedback.play(hui::audio::Cue::focus);
        if (!input.is_pressed(hui::Action::confirm)) return Action::none;
        feedback.play(hui::audio::Cue::select);
        if (confirm_)
        {
            if (focus_ == 1)
            {
                discord::Request request;
                request.kind = discord::Request::Kind::remoteplay_activate;
                requests.push_back(request);
                page_ = Page::activating;
            }
            confirm_ = false;
            focus_ = 0;
            return Action::none;
        }
        if (page_ == Page::activate || page_ == Page::failed)
        {
            confirm_ = true;
            focus_ = 0;
            return Action::none;
        }
        if (focus_ == 1)
        {
            pin_.reset();
            entering_pin_ = true;
            return Action::none;
        }
        request_pairing(requests, target_);
    }
    pair_sent_ = true;
    pair_poll_ = s.voice_seq;
    page_ = Page::pairing;
    focus_ = 0;
    return Action::none;
}

void GoLiveSetup::draw(const discord::Snapshot &s, DrawList &list) const
{
    const auto &fonts = ink_.fonts;
    list.rounded_rect({0, 0, 1920, 1080}, 0, kGround);
    ui::text(list, fonts.display, "Set up Remote Play", 104, 112, 66, kText);
    // Why this is needed, on every page.
    ui::text(list, fonts.regular,
             s.voice.encoder_failed
                 ? "Go Live can't use this PS5's encoder, so it streams through Remote Play as a second local user."
             : s.voice.encoder == "refused" && s.prefs.golive_method == 0
                 ? "The encoder didn't work, so Go Live can stream through Remote Play as a second local user."
             : s.prefs.golive_method == 1
                 ? "Go Live is set to Remote Play, which streams as a second local user."
                 : "Go Live can stream through Remote Play as a second local user.",
             104, 164, 30, kDim);
    rail(list, ink_, discord::setup_step(page_), show_restart_);
    float y = 354;
    int number = 0;
    const auto heading = [&](std::string_view title) {
        ui::text(list, fonts.display, title, left, 292, 48, kText);
    };
    const auto action = [&](std::string_view text, std::string_view label = "", std::string_view end = ".") {
        ui::text(list, fonts.semibold, std::to_string(++number) + ".", left, y, 30, kDim);
        float x = left + 46;
        x += ui::text(list, fonts.regular, text, x, y, 30, kText);
        if (!label.empty()) x += ui::text(list, fonts.semibold, label, x, y, 30, kText);
        ui::text(list, fonts.regular, end, x, y, 30, kText);
        y += 44;
    };
    const auto username = [&] {
        list.rounded_rect({left, y + 4, width, 140}, kCardRadius, kRaised);
        ui::text(list, fonts.display, discord::kGoLiveUser, left + 36, y + 98, 72, kText);
        y += 194;
    };
    std::string note;
    if (confirm_)
    {
        heading("Activate dcord-live-dummy?");
        note = "Dcord will activate this user on this PS5 only. After the restart, Dcord also turns on "
               "Remote Play for this user. Your own account isn't touched. No PSN sign-in.";
    }
    else if (entering_pin_)
    {
        const Rect card{left, 208, width, 520};
        list.rounded_rect(card, kCardRadius, kRaised);
        ui::text(list, fonts.display, "Enter PIN", left + 58, 300, 48, kText);
        pin_.draw(ink_, list, card, false);
    }
    else switch (page_)
    {
    case Page::checking: heading("Checking your PS5…"); break;
    case Page::restore_failed:
        heading("Account settings couldn't be restored");
        action("Stop setup and get help");
        break;
    case Page::activating:
        heading("Activating…");
        note = "Keep your PS5 on and don't change users.";
        break;
    case Page::failed:
        heading("Activation failed");
        note = s.activation == discord::Activation::failed ? "Dcord restored the previous settings." : s.activation_error;
        break;
    case Page::wrong_name:
        heading("Fix the username");
        action("Change ", discord::similar_user(s.voice), " to the name below.");
        username();
        note = "Use lowercase letters.";
        break;
    case Page::create:
        heading("Create a local user");
        action("Open ", menus.add);
        action("Choose ", menus.offline);
        action("Enter the name below");
        username();
        action("Switch back to your account and reopen Dcord");
        break;
    case Page::return_to_activate:
        heading("Switch back to your account");
        action("Open Dcord");
        action("Choose ", "Settings > Go Live > Set up Remote Play");
        break;
    case Page::activate:
        heading("Activate this user");
        username();
        note = "Your PS5 needs a restart afterwards.";
        break;
    case Page::restart:
        heading("Restart your PS5");
        action("Save your game");
        action("Choose ", menus.restart);
        action("Load the jailbreak again and reopen Dcord");
        note = "Rest mode isn't enough.";
        break;
    case Page::remote_play:
        if (enabling_)
        {
            heading("Turning on Remote Play…");
            break;
        }
        heading("Turn on Remote Play");
        action("Open ", menus.remote);
        action("Choose ", menus.enable);
        action("Select the user below");
        username();
        note = "Setup continues automatically when Remote Play is on.";
        break;
    case Page::switch_user:
        heading("Switch users");
        action("Choose ", menus.switch_user);
        action("Select the user below");
        action("Open Dcord");
        username();
        break;
    case Page::pair:
        heading("Pair this PS5");
        note = "Dcord gets the PIN for you.";
        break;
    case Page::pairing: heading("Pairing…"); break;
    case Page::pair_failed:
        heading("Pairing failed");
        note = s.voice.pair_error;
        break;
    case Page::switch_back:
        heading("Switch back to your account");
        action("Choose ", menus.switch_user);
        action("Select your account");
        break;
    case Page::ready: return;
    }

    const char *lock = discord::setup_lock(s.voice);
    if (lock) note = lock;
    if (!note.empty())
        ui::paragraph(list, fonts.regular, note, left, y + 24, 30, width, 44, confirm_ ? kText : kDim);
    const Buttons b = buttons(page_, confirm_);
    const char *labels[] = {b.first, b.second};
    for (int i = 0; i < 2 && labels[i] && !entering_pin_; ++i)
    {
        const Rect button{left + 320 * i, 932, 300, 66};
        const bool on = !lock && i == focus_;
        list.rounded_rect(button, 33, on ? kCoral : kRaisedHigh);
        ui::text(list, fonts.semibold, labels[i], button.cx(), button.cy() + 9, 26,
                 lock ? kFaint : on ? kOnCoral : kText, Align::center);
        if (on) focus_outline(list, button, 33, 1);
    }
    if (page_ == Page::activating) return;
    const bool close = s.voice.rp_dummy.in_front && !entering_pin_ && !confirm_;
    const ui::Hint hints[] = {{ui::Button::cross, entering_pin_ ? "Pair" : "Select"},
                              {ui::Button::circle, close ? "Close" : "Back"}};
    ui::HintLayout layout;
    layout.size = 34;
    layout.text_size = 23;
    layout.cy = kHintsBaseline;
    const int skip = lock || !b.first ? 1 : 0;
    ui::draw_hints(list, fonts, hint_glyphs(), hints + skip, 2 - skip, 1920 - kMargin, true, layout);
}
} // namespace screens
