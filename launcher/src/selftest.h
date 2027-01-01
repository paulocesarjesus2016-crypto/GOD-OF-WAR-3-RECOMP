#pragma once
#include <string>

// Headless launcher test (--self-test [relatorio.txt]).
// Creates a throw-away tree under %TEMP%, exercises PARAM.SFO parsing, INI
// round-trip, game location, build status, AppState::CanPlay, SHA-256 and log
// tail reading, writes a report and returns 0 when every check passed.
int RunLauncherSelfTest(const std::wstring& report_path);
