// SPDX-License-Identifier: GPL-3.0-or-later
#include "music.hpp"

#include <algorithm>
#include <cctype>

namespace a1503::app {

namespace fs = std::filesystem;

namespace {
std::string utf8_path(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}
constexpr int kBufferBytes = 192 * 1024;
constexpr int kLowWaterBytes = kBufferBytes / 2;
}  // namespace

Music::Music(const fs::path& data) {
    // The departure group opens the session. The normal group repeats thereafter.
    read_group(data / "Music" / "discover");
    first_normal_ = track_count();
    read_group(data / "Music" / "normal");
    if (first_normal_ == track_count()) first_normal_ = 0;
}

Music::~Music() {
    stream_.reset();
    if (audio_initialized_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void Music::read_group(const fs::path& directory) {
    std::vector<Track> tracks;
    std::error_code error;
    for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
        auto ext = it->path().extension().string();
        std::ranges::transform(ext, ext.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        std::error_code info;
        if (ext == ".wav" && it->is_regular_file(info)) {
            tracks.push_back({it->path(), utf8_path(it->path().stem())});
        }
    }
    std::ranges::sort(tracks, {}, &Track::title);
    for (auto& track : tracks) tracks_.push_back(std::move(track));
}

void Music::select(int track) {
    if (track < 0 || track >= track_count()) return;
    if (!preview_ || selected_ != track) loaded_ = -1;
    selected_ = track;
    enabled_ = true;
    preview_ = true;
}

void Music::toggle_track(int track) {
    if (track < first_normal_ || track >= track_count()) return;
    auto& song = tracks_[static_cast<std::size_t>(track)];
    song.in_playlist = !song.in_playlist;
}

int Music::next_track(int from) const {
    // At most one traversal of the looping group, including when every song is unchecked.
    for (int attempt = 0; attempt < track_count(); ++attempt) {
        if (++from >= track_count()) from = first_normal_;
        if (in_playlist(from)) return from;
    }
    return -1;
}

void Music::set_volume(float volume) {
    volume_ = std::clamp(volume, 0.0f, 1.0f);
    if (stream_) SDL_SetAudioStreamGain(stream_.get(), volume_);
}

void Music::stop_with_error(const char* operation) {
    SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "Music %s: %s", operation, SDL_GetError());
    stream_.reset();
    samples_.reset();
    running_ = false;
    failed_ = true;
}

bool Music::open_device() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        stop_with_error("initialization");
        return false;
    }
    audio_initialized_ = true;
    stream_.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr, nullptr, nullptr));
    if (!stream_) {
        stop_with_error("output");
        return false;
    }
    SDL_SetAudioStreamGain(stream_.get(), volume_);
    return true;
}

bool Music::load_track() {
    SDL_ClearAudioStream(stream_.get());
    samples_.reset();
    length_ = sent_ = 0;
    const int first = selected_;
    for (int attempt = 0; attempt < track_count(); ++attempt) {
        const auto& track = tracks_[static_cast<std::size_t>(selected_)];
        const auto path = utf8_path(track.file);
        SDL_AudioSpec format{};
        Uint8* decoded = nullptr;
        if (SDL_LoadWAV(path.c_str(), &format, &decoded, &length_) && length_ &&
            SDL_SetAudioStreamFormat(stream_.get(), &format, nullptr)) {
            samples_.reset(decoded);
            frame_bytes_ = static_cast<Uint32>(SDL_AUDIO_FRAMESIZE(format));
            loaded_ = selected_;
            return true;
        }
        SDL_free(decoded);
        SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "Music track %s: %s", track.title.c_str(), SDL_GetError());
        preview_ = false;
        selected_ = next_track(selected_);
        if (selected_ < 0 || selected_ == first) break;
    }
    enabled_ = false;  // A later explicit selection can still play a readable file.
    if (selected_ < 0) selected_ = first_normal_;
    if (running_) SDL_PauseAudioStreamDevice(stream_.get());
    running_ = false;
    return false;
}

void Music::update(bool playing) {
    if (!playing || !enabled_ || !available()) {
        if (running_) {
            SDL_PauseAudioStreamDevice(stream_.get());
            running_ = false;
        }
        return;
    }
    if (!stream_ && !open_device()) return;
    int queued = SDL_GetAudioStreamQueued(stream_.get());
    if (queued < 0) {
        stop_with_error("queue");
        return;
    }
    if (loaded_ >= 0 && sent_ == length_ && queued == 0 && SDL_GetAudioStreamAvailable(stream_.get()) == 0) {
        preview_ = false;
        selected_ = next_track(selected_);
        loaded_ = -1;
    }
    if (!preview_ && (selected_ < 0 || !in_playlist(selected_))) {
        selected_ = next_track(selected_ < 0 ? track_count() - 1 : selected_);
        loaded_ = -1;
        if (selected_ < 0) {
            SDL_ClearAudioStream(stream_.get());
            if (running_) SDL_PauseAudioStreamDevice(stream_.get());
            running_ = false;
            return;
        }
    }
    if (loaded_ < 0) {
        if (!load_track()) return;
        queued = 0;
    }
    // Buffer a short stretch of music, aligned to complete sample frames.
    if (queued < kLowWaterBytes && sent_ < length_) {
        const auto room = static_cast<Uint32>(kBufferBytes - queued);
        const Uint32 count = std::min(room - room % frame_bytes_, length_ - sent_);
        if (!SDL_PutAudioStreamData(stream_.get(), samples_.get() + sent_, static_cast<int>(count))) {
            stop_with_error("queue");
            return;
        }
        sent_ += count;
        if (sent_ == length_) SDL_FlushAudioStream(stream_.get());
    }
    if (!running_) {
        if (!SDL_ResumeAudioStreamDevice(stream_.get())) {
            stop_with_error("playback");
            return;
        }
        running_ = true;
    }
}

}  // namespace a1503::app
