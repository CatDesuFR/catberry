// Sounds that stand in for the game's: 16-bit WAV files named by the id of its sound.
#pragma once

#include "files.h"

struct Sound {
    int channels = 0, rate = 0;
    std::vector<int16_t> samples;  // of all channels in turn
    float seconds() const { return channels && rate ? float(samples.size()) / float(channels * rate) : 0; }
};
bool soundId(const std::string &id, int &channels, int &rate);  // 0123456789abcdef-2-48000
Sound readSound(const fs::path &file);                            // WAV, MP3, OGG or FLAC; throws Fail
Sound converted(const Sound &s, int channels, int rate);
std::string wav(const Sound &s);

struct Heard {  // what the game played, by the engine
    std::string id;
    float seconds = 0;
    int times = 0;
};
std::vector<Heard> heardSounds(const fs::path &mods);

// Plays one at a time, from the start. False without a sound device.
bool play(const Sound &s);
bool playing();
void stopPlaying();
void endSound();  // gives the device back
