#pragma once

#include <SDL2/SDL_mixer.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sl {

enum class SfxId : size_t {
    Navigate = 0,
    Confirm = 1,
    Back = 2,
    OpenMenu = 3,
    Error = 4,
    Count = 5
};

class AudioManager {
public:
    AudioManager() = default;
    ~AudioManager();

    AudioManager(const AudioManager&) = delete;
    AudioManager& operator=(const AudioManager&) = delete;

    bool init(const std::string& baseDir, bool sdmcAvailable, int sfxVolume, int bgmVolume);
    void shutdown();

    void playSfx(SfxId id);
    void setSfxVolume(int volume); // 0..100
    void setBgmVolume(int volume); // 0..100

    int sfxVolume() const { return sfxVolume_; }
    int bgmVolume() const { return bgmVolume_; }
    bool ready() const { return ready_; }

private:
    bool loadCustomOrSynthSfx(const std::string& audioDir, SfxId id);
    void startAmbientBgm(const std::string& audioDir, bool sdmcAvailable);
    void updateBudget();

    bool ready_ = false;
    int sfxVolume_ = 75;
    int bgmVolume_ = 35;

    Mix_Chunk* sfx_[static_cast<size_t>(SfxId::Count)]{};
    std::vector<uint8_t> sfxRaw_[static_cast<size_t>(SfxId::Count)]{};

    // BGM pode vir de arquivo streamado no SD (Mix_Music) ou pad sintetizado leve em RAM
    Mix_Music* bgmMusic_ = nullptr;
    Mix_Chunk* bgmSynth_ = nullptr;
    std::vector<uint8_t> bgmSynthRaw_;
    int bgmChannel_ = -1;
};

} // namespace sl
