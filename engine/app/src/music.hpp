// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace a1503::app {

class Music {
public:
    explicit Music(const std::filesystem::path& data);
    ~Music();

    int track_count() const { return static_cast<int>(tracks_.size()); }
    int selected() const { return selected_; }
    const std::string& title(int index) const { return tracks_[static_cast<std::size_t>(index)].title; }
    int normal_begin() const { return first_normal_; }
    bool in_playlist(int track) const { return tracks_[static_cast<std::size_t>(track)].in_playlist; }
    void toggle_track(int track);
    bool previewing(int track) const { return preview_ && enabled_ && selected_ == track; }
    bool available() const { return !tracks_.empty() && !failed_; }
    float volume() const { return volume_; }

    void update(bool playing);
    void pause_preview() { enabled_ = false; }
    void select(int track);
    void set_volume(float volume);

private:
    struct Track {
        std::filesystem::path file;
        std::string title;
        bool in_playlist = true;
    };
    void read_group(const std::filesystem::path& directory);
    bool open_device();
    bool load_track();
    int next_track(int from) const;
    void stop_with_error(const char* operation);

    struct StreamDeleter { void operator()(SDL_AudioStream* stream) const { SDL_DestroyAudioStream(stream); } };
    struct SamplesDeleter { void operator()(Uint8* samples) const { SDL_free(samples); } };
    std::vector<Track> tracks_;
    int first_normal_ = 0;
    int selected_ = 0;
    int loaded_ = -1;
    std::unique_ptr<SDL_AudioStream, StreamDeleter> stream_;
    std::unique_ptr<Uint8, SamplesDeleter> samples_;
    Uint32 length_ = 0;
    Uint32 frame_bytes_ = 1;
    Uint32 sent_ = 0;
    float volume_ = 0.60f;
    bool enabled_ = true;
    bool preview_ = false;
    bool running_ = false;
    bool audio_initialized_ = false;
    bool failed_ = false;
};

}  // namespace a1503::app
