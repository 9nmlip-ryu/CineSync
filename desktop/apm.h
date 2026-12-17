#pragma once
#include <array>
#include <cstdint>

// Synchronous WebRTC audio processing through the LiveKit 1.3 native ABI.
// Only used by the audio thread. Each Opus frame contains two 10 ms blocks.
class AudioProcessor {
    uint64_t handle=0;
    bool apply(short *samples,bool reverse);
public:
    AudioProcessor()=default;
    AudioProcessor(const AudioProcessor&)=delete;
    AudioProcessor& operator=(const AudioProcessor&)=delete;
    ~AudioProcessor(){clear();}
    bool open(bool echo,bool agc,bool noise);
    void delay(int ms);
    void clear();
    bool active() const {return handle!=0;}
    bool render(const std::array<short,1920> &stereo);
    bool capture(std::array<short,960> &mono);
};
