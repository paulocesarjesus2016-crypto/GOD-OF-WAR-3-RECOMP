#pragma once
#include <string>

// Background music (MCI / winmm): looped playback of a local audio file.
// The project ships no audio; the user drops music.mp3 / music.wav (etc.)
// in launcher\assets or beside the EXE.
namespace music {

// Searches launcher\assets (project root), <exe>\assets and <exe> for
// music.*, theme.*, bgm.*, gow3.* (.mp3 before .wav). Returns "" if none.
std::wstring FindFile(const std::wstring& root);

// Opens the file and starts playing it. Returns false on failure.
bool Start(const std::wstring& path);

// Stops playback and closes the MCI device.
void Stop();

// True while a device is open.
bool Active();

// True while the device reports mode "playing".
bool Playing();

// Call from the UI timer: restarts the track from the beginning when it ends.
void Tick();

}  // namespace music
