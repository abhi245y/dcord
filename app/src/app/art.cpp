// ps5-discord - Loads or paints the placeholder art and puts it into textures.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/art.hpp"

#include <atomic>
#include <cstdio>
#include <pthread.h>
#include <utility>

#include "app/painter.hpp"
#include "core/save_file.hpp"
#include "third_party/stb/stb_image.h"

namespace hui::app
{

namespace
{

struct Pixels
{
    int w = 0, h = 0; // 0: there is none
    std::vector<std::uint8_t> rgba;
};

Pixels read_image(const std::string &path)
{
    std::string data;
    if (!save::read_file(path, &data, 16u << 20)) // the emoji atlas is past the 4 MB default
        return {};
    Pixels out;
    int n = 0;
    std::uint8_t *px = stbi_load_from_memory(reinterpret_cast<const std::uint8_t *>(data.data()),
                                             static_cast<int>(data.size()), &out.w, &out.h, &n, 4);
    if (!px)
        return {};
    out.rgba.assign(px, px + static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4);
    stbi_image_free(px);
    return out;
}

} // namespace

ArtSet load_art(gfx::Renderer &renderer, const std::string &dir)
{
    ArtSet art;
    art.avatars.resize(kAvatarArt);
    art.scenes.resize(kSceneArt);
    const Pixels emoji = read_image(dir + "/emoji.png");
    if (emoji.w > 0)
        art.emoji = renderer.batch().create_texture(emoji.w, emoji.h, emoji.rgba.data());
    art.emoji_w = emoji.w, art.emoji_h = emoji.h;
    return art;
}

// One picture on its way, made on a thread of its own.
struct Stock::Job
{
    const theme_data *theme = nullptr;
    int slot = 0;
    std::string file; // read this one instead of painting
    Pixels made;
    std::atomic<bool> done{false};
    pthread_t thread{};
    bool started = false;

    void run()
    {
        const bool scene = slot < kSceneArt;
        if (!file.empty())
            made = read_image(file);
        else
        {
            made.w = scene ? 768 : 256, made.h = scene ? 432 : 256;
            made.rgba = paint(*theme, static_cast<std::uint32_t>(slot), made.w, made.h, !scene);
        }
        done = true;
    }
};

Stock::Stock(std::string dir) : dir_(std::move(dir)) {}

Stock::~Stock()
{
    for (auto &job : jobs_)
        if (job && job->started)
            pthread_join(job->thread, nullptr);
}

bool Stock::follow(gfx::Renderer &renderer, const theme_data &theme, ArtSet &art)
{
    if (theme_ != &theme)
        theme_ = &theme, next_ = 0;
    bool busy = false, uploaded = false;
    for (auto &job : jobs_)
    {
        if (job && job->done && !uploaded)
        {
            if (job->started)
                pthread_join(job->thread, nullptr);
            // One that was begun for the theme before is dropped; a missing file leaves the flat colour.
            if (job->theme == theme_)
            {
                std::uint32_t &old = job->slot < kSceneArt ? art.scenes[static_cast<std::size_t>(job->slot)]
                                                           : art.avatars[static_cast<std::size_t>(job->slot - kSceneArt)];
                renderer.batch().destroy_texture(old);
                old = job->made.rgba.empty() ? 0 : renderer.batch().create_texture(job->made.w, job->made.h, job->made.rgba.data());
                uploaded = true; // one a frame
            }
            job.reset();
        }
        if (!job && next_ < kSceneArt + kAvatarArt)
        {
            job = std::make_unique<Job>();
            job->theme = theme_;
            job->slot = next_++;
            if (theme.art[0] == 0) // painted by hand: assets/art
            {
                char name[32];
                const bool scene = job->slot < kSceneArt;
                std::snprintf(name, sizeof name, scene ? "/scene-%02d.jpg" : "/avatar-%02d.jpg",
                              scene ? job->slot : job->slot - kSceneArt);
                job->file = dir_ + name;
            }
            pthread_attr_t attr;
            pthread_attr_init(&attr);
            pthread_attr_setstacksize(&attr, 1u << 20); // reading a JPEG
            job->started = pthread_create(
                               &job->thread, &attr,
                               [](void *self) -> void * {
                                   static_cast<Job *>(self)->run();
                                   return nullptr;
                               },
                               job.get()) == 0;
            pthread_attr_destroy(&attr);
            if (!job->started) // no thread to be had: again on the next frame
            {
                next_ = job->slot;
                job.reset();
                busy = true;
            }
        }
        busy = busy || job;
    }
    return busy;
}

} // namespace hui::app
