#include "audio/audio_manager.hpp"
#include "core/memory_budget.hpp"
#include "imagens/sd_storage.hpp"
#include "sistema/logger.hpp"

#include <algorithm>
#include <cmath>

namespace sl {

namespace {

constexpr int kSampleRate = 44100;
constexpr double kTwoPi = 6.28318530717958647692;

int16_t clampSample(double v) {
    return static_cast<int16_t>(std::clamp(static_cast<int>(std::lround(v * 32767.0)), -32767, 32767));
}

// Síntese de tons cristalinos espaciais (estéreo 16-bit, sem depender de arquivos externos)
std::vector<uint8_t> synthToneBuffer(
    double durationSec,
    const std::vector<double>& freqs,
    double decayRate,
    double stereoSpread,
    double gain,
    bool chordSwell = false
) {
    const size_t frames = static_cast<size_t>(durationSec * kSampleRate);
    std::vector<uint8_t> raw(frames * 4U, 0); // 2 canais * 2 bytes
    auto* out = reinterpret_cast<int16_t*>(raw.data());

    for (size_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(kSampleRate);
        const double attack = chordSwell
            ? std::min(1.0, t / 0.035)
            : std::min(1.0, t / 0.004);
        const double env = attack * std::exp(-t * decayRate);

        double l = 0.0;
        double r = 0.0;
        for (size_t n = 0; n < freqs.size(); ++n) {
            const double f = freqs[n];
            const double phase = kTwoPi * f * t;
            const double detune = stereoSpread * (static_cast<double>(n) * 0.6 + 1.0);
            const double harmonic = std::sin(phase) * 0.72 + std::sin(phase * 2.0) * 0.20 + std::sin(phase * 3.0) * 0.08;
            const double pan = (freqs.size() > 1) ? (static_cast<double>(n) / static_cast<double>(freqs.size() - 1)) : 0.5;
            l += harmonic * (1.0 - pan * 0.45) + std::sin(phase + detune) * 0.12;
            r += harmonic * (0.55 + pan * 0.45) + std::sin(phase - detune) * 0.12;
        }
        const double norm = freqs.empty() ? 1.0 : (gain / static_cast<double>(freqs.size()));
        out[i * 2] = clampSample(l * env * norm);
        out[i * 2 + 1] = clampSample(r * env * norm);
    }
    return raw;
}

std::vector<uint8_t> synthAmbientLoop() {
    // Loop harmônico suave de ~4 segundos (~689 KiB PCM 16-bit estéreo, cabe folgado nos 4 MiB)
    constexpr double kDuration = 4.0;
    const size_t frames = static_cast<size_t>(kDuration * kSampleRate);
    std::vector<uint8_t> raw(frames * 4U, 0);
    auto* out = reinterpret_cast<int16_t*>(raw.data());

    // Acorde ambiente calmo (frequências em Hz com períodos exatos para loop contínuo)
    static constexpr double kNotes[4] = {110.0, 164.75, 220.0, 277.25};

    for (size_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(kSampleRate);
        const double slowLfo = 0.75 + 0.25 * std::sin(kTwoPi * (t / kDuration));

        double l = 0.0;
        double r = 0.0;
        for (int n = 0; n < 4; ++n) {
            const double f = kNotes[n];
            const double mod = 0.8 + 0.2 * std::sin(kTwoPi * ((n + 1) * 0.25) * t);
            l += std::sin(kTwoPi * f * t + n * 0.35) * mod;
            r += std::sin(kTwoPi * f * t + 0.45 + n * 0.25) * mod;
        }

        // Crossfade suave nas bordas para zero clique no loop
        double fade = 1.0;
        if (t < 0.08) fade = t / 0.08;
        else if (t > kDuration - 0.08) fade = (kDuration - t) / 0.08;

        const double gain = 0.055 * slowLfo * fade;
        out[i * 2] = clampSample(l * gain);
        out[i * 2 + 1] = clampSample(r * gain);
    }
    return raw;
}

const char* sfxFilename(SfxId id) {
    switch (id) {
        case SfxId::Navigate: return "navigate";
        case SfxId::Confirm: return "confirm";
        case SfxId::Back: return "back";
        case SfxId::OpenMenu: return "menu";
        case SfxId::Error: return "error";
        case SfxId::Count: break;
    }
    return "navigate";
}

int toMixVolume(int pct) {
    return (std::clamp(pct, 0, 100) * MIX_MAX_VOLUME) / 100;
}

} // namespace

AudioManager::~AudioManager() {
    shutdown();
}

bool AudioManager::init(const std::string& baseDir, bool sdmcAvailable, int sfxVolume, int bgmVolume) {
    shutdown();
    sfxVolume_ = std::clamp(sfxVolume, 0, 100);
    bgmVolume_ = std::clamp(bgmVolume, 0, 100);

    if (Mix_OpenAudio(kSampleRate, AUDIO_S16SYS, 2, 1024) < 0) {
        logWarn("audio", std::string("Mix_OpenAudio falhou: ") + Mix_GetError());
        return false;
    }

    Mix_AllocateChannels(8);
    Mix_ReserveChannels(1); // Canal 0 reservado para pad ambiente se não houver arquivo BGM

    const std::string audioDir = baseDir + "/audio";
    for (size_t i = 0; i < static_cast<size_t>(SfxId::Count); ++i) {
        loadCustomOrSynthSfx(audioDir, static_cast<SfxId>(i));
    }

    startAmbientBgm(audioDir, sdmcAvailable);
    ready_ = true;
    setSfxVolume(sfxVolume_);
    setBgmVolume(bgmVolume_);
    updateBudget();
    logInfo("audio", "Subsistema de audio iniciado (SFX cristalinos + BGM ambiente)");
    return true;
}

bool AudioManager::loadCustomOrSynthSfx(const std::string& audioDir, SfxId id) {
    const size_t idx = static_cast<size_t>(id);
    const std::string stem = audioDir + "/" + sfxFilename(id);

    static const char* kExts[] = {".wav", ".ogg"};
    for (const char* ext : kExts) {
        const std::string candidate = stem + ext;
        if (fileExists(candidate)) {
            Mix_Chunk* chunk = Mix_LoadWAV(candidate.c_str());
            if (chunk) {
                sfx_[idx] = chunk;
                return true;
            }
        }
    }

    // Fallback cristalino sintetizado em memória
    std::vector<uint8_t> pcm;
    switch (id) {
        case SfxId::Navigate:
            pcm = synthToneBuffer(0.055, {1046.5, 1567.98}, 42.0, 0.25, 0.34);
            break;
        case SfxId::Confirm:
            pcm = synthToneBuffer(0.17, {880.0, 1318.51, 1760.0}, 15.0, 0.32, 0.42, true);
            break;
        case SfxId::Back:
            pcm = synthToneBuffer(0.12, {659.25, 523.25}, 24.0, 0.22, 0.36);
            break;
        case SfxId::OpenMenu:
            pcm = synthToneBuffer(0.22, {587.33, 880.0, 1174.66}, 11.0, 0.40, 0.38, true);
            break;
        case SfxId::Error:
            pcm = synthToneBuffer(0.18, {220.0, 207.65}, 18.0, 0.12, 0.36);
            break;
        case SfxId::Count:
            break;
    }

    if (!pcm.empty()) {
        sfxRaw_[idx] = std::move(pcm);
        sfx_[idx] = Mix_QuickLoad_RAW(sfxRaw_[idx].data(), static_cast<Uint32>(sfxRaw_[idx].size()));
    }
    return sfx_[idx] != nullptr;
}

void AudioManager::startAmbientBgm(const std::string& audioDir, bool sdmcAvailable) {
    if (sdmcAvailable) {
        static const char* kExts[] = {".ogg", ".mp3", ".wav"};
        for (const char* ext : kExts) {
            const std::string path = audioDir + "/bgm" + ext;
            if (fileExists(path)) {
                bgmMusic_ = Mix_LoadMUS(path.c_str());
                if (bgmMusic_) {
                    Mix_PlayMusic(bgmMusic_, -1);
                    logInfo("audio", "BGM streamada do SD: " + path);
                    return;
                }
            }
        }
    }

    bgmSynthRaw_ = synthAmbientLoop();
    if (!bgmSynthRaw_.empty()) {
        bgmSynth_ = Mix_QuickLoad_RAW(bgmSynthRaw_.data(), static_cast<Uint32>(bgmSynthRaw_.size()));
        if (bgmSynth_) {
            bgmChannel_ = Mix_PlayChannel(0, bgmSynth_, -1);
        }
    }
}

void AudioManager::playSfx(SfxId id) {
    if (!ready_ || sfxVolume_ <= 0) return;
    const size_t idx = static_cast<size_t>(id);
    if (idx >= static_cast<size_t>(SfxId::Count) || !sfx_[idx]) return;
    // Usa canais 1..7 para não interferir com o canal 0 da música ambiente
    Mix_PlayChannel(-1, sfx_[idx], 0);
}

void AudioManager::setSfxVolume(int volume) {
    sfxVolume_ = std::clamp(volume, 0, 100);
    if (!ready_) return;
    const int mv = toMixVolume(sfxVolume_);
    for (size_t i = 0; i < static_cast<size_t>(SfxId::Count); ++i) {
        if (sfx_[i]) {
            Mix_VolumeChunk(sfx_[i], mv);
        }
    }
}

void AudioManager::setBgmVolume(int volume) {
    bgmVolume_ = std::clamp(volume, 0, 100);
    if (!ready_) return;
    const int mv = toMixVolume(bgmVolume_);
    if (bgmMusic_) {
        Mix_VolumeMusic(mv);
    }
    if (bgmSynth_) {
        Mix_VolumeChunk(bgmSynth_, mv);
    }
}

void AudioManager::updateBudget() {
    size_t count = 0;
    size_t bytes = 0;
    for (size_t i = 0; i < static_cast<size_t>(SfxId::Count); ++i) {
        if (sfx_[i]) {
            ++count;
            bytes += sfxRaw_[i].empty() ? static_cast<size_t>(sfx_[i]->alen) : sfxRaw_[i].size();
        }
    }
    if (bgmMusic_) {
        ++count;
        bytes += 512U * 1024U; // Buffer de streaming estimado
    } else if (bgmSynth_) {
        ++count;
        bytes += bgmSynthRaw_.size();
    }
    MemoryBudget::instance().setSimpleUsage(CacheBucket::Audio, count, bytes);
}

void AudioManager::shutdown() {
    if (ready_) {
        Mix_HaltChannel(-1);
        Mix_HaltMusic();
    }

    for (size_t i = 0; i < static_cast<size_t>(SfxId::Count); ++i) {
        if (sfx_[i]) {
            Mix_FreeChunk(sfx_[i]);
            sfx_[i] = nullptr;
        }
        sfxRaw_[i].clear();
    }

    if (bgmMusic_) {
        Mix_FreeMusic(bgmMusic_);
        bgmMusic_ = nullptr;
    }
    if (bgmSynth_) {
        Mix_FreeChunk(bgmSynth_);
        bgmSynth_ = nullptr;
    }
    bgmSynthRaw_.clear();
    bgmChannel_ = -1;

    if (ready_) {
        Mix_CloseAudio();
        ready_ = false;
    }
    MemoryBudget::instance().setSimpleUsage(CacheBucket::Audio, 0, 0);
}

} // namespace sl
