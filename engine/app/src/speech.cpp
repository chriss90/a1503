// SPDX-License-Identifier: GPL-3.0-or-later
#include "speech.hpp"

#include "a1503/assets/text_file.hpp"
#include "game_folder.hpp"

#include <algorithm>
#include <exception>

namespace a1503::app {

namespace fs = std::filesystem;

namespace {

bool has_directory(const fs::path& path) {
    std::error_code error;
    return fs::is_directory(path, error);
}

std::vector<std::string> speech_groups(const fs::path& path) {
    try {
        const auto text = assets::TextFile::load(path);
        if (const auto* groups = text.section("SPEECHGROUP")) return *groups;
    } catch (const std::exception&) {
        // Speech is optional on installations without a language file.
    }
    return {};
}

fs::path speech_folder(const fs::path& data) {
    const auto texts = texts_file(data);
    const auto groups = speech_groups(texts);
    const auto languages = data / "Languages";
    std::vector<fs::path> banks;
    std::error_code error;
    for (fs::directory_iterator it(languages, error), end; !error && it != end; it.increment(error)) {
        const auto bank = it->path() / "Speech";
        if (!has_directory(bank)) continue;
        banks.push_back(it->path());
    }
    std::ranges::sort(banks);
    if (!groups.empty()) {
        for (const auto& language : banks) {
            if (speech_groups(language / "Texte.dat") == groups) return language / "Speech";
        }
    }
    if (has_directory(data / "Speech")) return data / "Speech";
    return banks.size() == 1 ? banks.front() / "Speech" : fs::path{};
}

}  // namespace

Speech::Speech(const fs::path& data) {
    enabled_.fill(true);
    const auto folder = speech_folder(data);
    if (folder.empty()) return;
    // The local status event records specify a first WAV number and a variant count.
    // Order matches Notice: fire, plague, exhausted ore, completed research.
    constexpr int variants[][2]{{1172, 6}, {1164, 8}, {1145, 7}, {1940, 7}};
    for (std::size_t i = 0; i < messages_.size(); ++i) {
        const auto [first, count] = variants[i];
        for (int id = first; id < first + count; ++id) {
            const auto wav = folder / (std::to_string(id) + ".wav");
            std::error_code error;
            if (fs::is_regular_file(wav, error)) messages_[i].clips.push_back(wav);
        }
    }
}

Speech::~Speech() {
    stream_.reset();
    if (audio_initialized_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

Speech::Category Speech::category_of(Notice notice) {
    switch (notice) {
    case Notice::ResearchComplete: return Category::RewardBuildings;
    case Notice::OreDepleted: return Category::Needs;
    default: return Category::Catastrophe;
    }
}

bool Speech::available() const {
    return !failed_ && std::ranges::any_of(messages_, [](const Message& message) { return !message.clips.empty(); });
}

void Speech::set_volume(float volume) {
    volume_ = std::clamp(volume, 0.0f, 1.0f);
    if (stream_) SDL_SetAudioStreamGain(stream_.get(), volume_);
}

bool Speech::available(Category category) const {
    if (failed_) return false;
    for (std::size_t i = 0; i < messages_.size(); ++i) {
        if (category_of(static_cast<Notice>(i)) == category && !messages_[i].clips.empty()) return true;
    }
    return false;
}

void Speech::toggle(Category category) {
    if (!available(category)) return;
    auto& on = enabled_[static_cast<std::size_t>(category)];
    on = !on;
    if (on) return;
    for (std::size_t i = 0; i < messages_.size(); ++i) {
        if (category_of(static_cast<Notice>(i)) == category) messages_[i].queued = false;
    }
    if (speaking_ && category_of(*speaking_) == category) {
        SDL_ClearAudioStream(stream_.get());
        speaking_.reset();
    }
}

void Speech::announce(Notice notice) {
    auto& message = messages_[static_cast<std::size_t>(notice)];
    if (!failed_ && !message.clips.empty() && enabled(category_of(notice)) && speaking_ != notice) message.queued = true;
}

void Speech::clear() {
    for (auto& message : messages_) message.queued = false;
    speaking_.reset();
    if (stream_) SDL_ClearAudioStream(stream_.get());
}

bool Speech::open_device() {
    audio_initialized_ = SDL_InitSubSystem(SDL_INIT_AUDIO);
    if (audio_initialized_) {
        stream_.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr, nullptr, nullptr));
        if (stream_) {
            SDL_SetAudioStreamGain(stream_.get(), volume_);
            if (SDL_ResumeAudioStreamDevice(stream_.get())) return true;
        }
    }
    SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "Speech output: %s", SDL_GetError());
    stream_.reset();
    failed_ = true;
    clear();
    return false;
}

bool Speech::play(Message& message) {
    for (std::size_t i = 0; i < message.clips.size(); ++i) {
        const auto path = message.clips[message.next].u8string();
        message.next = (message.next + 1) % message.clips.size();
        const std::string file(path.begin(), path.end());
        SDL_AudioSpec format{};
        Uint8* decoded = nullptr;
        Uint32 length = 0;
        const bool ok = SDL_LoadWAV(file.c_str(), &format, &decoded, &length) && length > 0 &&
                        length <= static_cast<Uint32>(SDL_MAX_SINT32) &&
                        SDL_SetAudioStreamFormat(stream_.get(), &format, nullptr) &&
                        SDL_PutAudioStreamData(stream_.get(), decoded, static_cast<int>(length));
        SDL_free(decoded);
        if (ok) {
            SDL_FlushAudioStream(stream_.get());
            return true;
        }
    }
    SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO, "Speech samples: %s", SDL_GetError());
    message.clips.clear();
    return false;
}

void Speech::update(bool playing) {
    if (!playing) {
        if (speaking_ || std::ranges::any_of(messages_, &Message::queued)) clear();
        return;
    }
    if (speaking_) {
        const int queued = SDL_GetAudioStreamQueued(stream_.get());
        if (queued > 0 || SDL_GetAudioStreamAvailable(stream_.get()) > 0) return;
        speaking_.reset();
    }
    for (std::size_t i = 0; i < messages_.size(); ++i) {
        auto& message = messages_[i];
        if (!message.queued) continue;
        message.queued = false;
        if (!stream_ && !open_device()) return;
        if (play(message)) {
            speaking_ = static_cast<Notice>(i);
            return;
        }
    }
}

}  // namespace a1503::app
