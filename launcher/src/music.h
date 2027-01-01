#pragma once
#include <string>

// Background music (MCI / winmm). The track is embedded in the launcher EXE
// as resource RCDATA 101 (launcher\assets\music.mp3 -> llvm-rc in
// scripts\build-launcher.ps1). At runtime it is extracted once to
// %TEMP%\gow3-recomp-bgm-<pid>.mp3 and played in a loop; music::Shutdown()
// removes the temporary file. A local file (music.*, theme.*, bgm.*, gow3.*)
// in launcher\assets, assets\ beside the EXE or beside the EXE takes priority.
namespace music {

// Searches launcher\assets (project root), <exe>\assets and <exe> for
// music.*, theme.*, bgm.*, gow3.* (.mp3 before .wav). Returns "" if none.
std::wstring FindFile(const std::wstring& root);

// True when this build carries the embedded track.
bool HasEmbedded();

// Size in bytes of the embedded track (0 when absent).
size_t EmbeddedSize();

// Extracts the embedded track to a temp file (once per process) and returns
// its path; "" when there is no embedded track or the write fails.
std::wstring EmbeddedPath();

// Local file (FindFile) when present, otherwise the embedded track.
std::wstring Resolve(const std::wstring& root);

// Opens the file and starts playing it. Returns false on failure.
bool Start(const std::wstring& path);

// Stops playback and closes the MCI device (the temp file is kept).
void Stop();

// Stops playback and deletes the extracted temp file (call on exit).
void Shutdown();

// True while a device is open.
bool Active();

// True while the device reports mode "playing".
bool Playing();

// Call from the UI timer: restarts the track from the beginning when it ends.
void Tick();

}  // namespace music
