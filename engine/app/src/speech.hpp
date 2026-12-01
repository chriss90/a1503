// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace a1503::app {

class Speech {
public:
    enum class Notice { Fire, Plague, OreDepleted, ResearchComplete };
    enum class Category {
        Catastrophe, RewardBuildings, Population, Needs, PopulationMoods, TradingPartner,
        Routes, ShipAttack, ShipNotification, SoldierAttack, SoldierNotification, Count
    };
    static constexpr auto category_count = static_cast<std::size_t>(Category::Count);
    float volume() const { return volume_; }
    void set_volume(float volume);

    explicit Speech(const std::filesystem::path& data);
    ~Speech();
    bool available() const;
    bool available(Category category) const;
    bool enabled(Category category) const { return enabled_[static_cast<std::size_t>(category)]; }
    void toggle(Category category);
    void announce(Notice notice);
    void update(bool playing);
    void clear();

private:
    struct Message {
        std::vector<std::filesystem::path> clips;
        std::size_t next = 0;
        bool queued = false;
    };
    static Category category_of(Notice notice);
    bool open_device();
    bool play(Message& message);

    struct StreamDeleter { void operator()(SDL_AudioStream* stream) const { SDL_DestroyAudioStream(stream); } };
    std::array<Message, 4> messages_;
    std::array<bool, category_count> enabled_;
    float volume_ = 1.0f;
    std::optional<Notice> speaking_;
    std::unique_ptr<SDL_AudioStream, StreamDeleter> stream_;
    bool audio_initialized_ = false;
    bool failed_ = false;
};

}  // namespace a1503::app
