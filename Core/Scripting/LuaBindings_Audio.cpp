#include "LuaBindings_Audio.h"
#include "../Audio/AudioManager.h"

namespace scripting {

void RegisterAudioBindings(sol::state& lua) {
    auto audioTable = lua.create_named_table("Audio");

    // --- SFX (clip-based) ---

    audioTable.set_function("LoadClip", [](const std::string& name, const std::string& path) -> bool {
        return audio::AudioManager::Instance().LoadClip(name, path);
    });

    audioTable.set_function("Play", [](const std::string& clipName, sol::optional<float> volume, sol::optional<bool> loop) -> uint32_t {
        return audio::AudioManager::Instance().Play(
            clipName,
            volume.value_or(1.0f),
            loop.value_or(false)
        );
    });

    audioTable.set_function("Stop", [](uint32_t handle) {
        audio::AudioManager::Instance().Stop(handle);
    });

    audioTable.set_function("StopAll", []() {
        audio::AudioManager::Instance().StopAll();
    });

    audioTable.set_function("SetVolume", [](uint32_t handle, float volume) {
        audio::AudioManager::Instance().SetVolume(handle, volume);
    });

    // --- Music (OGG streaming) ---

    audioTable.set_function("PlayMusic", [](const std::string& path, sol::optional<float> fadeIn) {
        audio::AudioManager::Instance().PlayMusic(path, fadeIn.value_or(0.0f));
    });

    audioTable.set_function("StopMusic", [](sol::optional<float> fadeOut) {
        audio::AudioManager::Instance().StopMusic(fadeOut.value_or(0.0f));
    });

    audioTable.set_function("CrossfadeTo", [](const std::string& path, sol::optional<float> duration) {
        audio::AudioManager::Instance().CrossfadeTo(path, duration.value_or(1.0f));
    });

    audioTable.set_function("PauseMusic", []() {
        audio::AudioManager::Instance().PauseMusic();
    });

    audioTable.set_function("ResumeMusic", []() {
        audio::AudioManager::Instance().ResumeMusic();
    });

    audioTable.set_function("IsMusicPlaying", []() -> bool {
        return audio::AudioManager::Instance().IsMusicPlaying();
    });

    // --- Volume ---

    audioTable.set_function("SetMasterVolume", [](float volume) {
        audio::AudioManager::Instance().SetMasterVolume(volume);
    });

    audioTable.set_function("GetMasterVolume", []() -> float {
        return audio::AudioManager::Instance().GetMasterVolume();
    });

    audioTable.set_function("SetMusicVolume", [](float volume) {
        audio::AudioManager::Instance().SetMusicVolume(volume);
    });

    audioTable.set_function("GetMusicVolume", []() -> float {
        return audio::AudioManager::Instance().GetMusicVolume();
    });

    audioTable.set_function("SetSFXVolume", [](float volume) {
        audio::AudioManager::Instance().SetSFXVolume(volume);
    });

    audioTable.set_function("GetSFXVolume", []() -> float {
        return audio::AudioManager::Instance().GetSFXVolume();
    });

    // --- Channel config ---

    audioTable.set_function("SetMaxSFXChannels", [](int max) {
        audio::AudioManager::Instance().SetMaxSFXChannels(max);
    });

    audioTable.set_function("GetMaxSFXChannels", []() -> int {
        return audio::AudioManager::Instance().GetMaxSFXChannels();
    });
}

} // namespace scripting
