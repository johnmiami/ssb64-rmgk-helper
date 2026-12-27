/*
 * Rosalie's Mupen GUI - https://github.com/Rosalie241/RMG
 *  Copyright (C) 2020-2025 Rosalie Wanders <rosalie@mailbox.org>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 3.
 *  You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>.
 */
#define CORE_INTERNAL
#include "ExternalInput.hpp"
#include "Library.hpp"
#include "Settings.hpp"
#include "Directories.hpp"

#include <fstream>
#include <string>
#include <vector>

#include <atomic>
#include <chrono>

namespace
{
constexpr int kPorts = 4;
constexpr long long kFreshMs = 1000;    // the game refreshes it at least every 250 ms

std::atomic<uint32_t> l_Value[kPorts];
std::atomic<long long> l_StampMs[kPorts];

long long nowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
} // namespace

CORE_EXPORT void CoreSetExternalInput(int port, uint32_t value)
{
    if (port < 0 || port >= kPorts)
        return;
    l_Value[port] = value;
    l_StampMs[port] = nowMs();
}

CORE_EXPORT bool CoreGetExternalInput(int port, uint32_t& value)
{
    if (port < 0 || port >= kPorts)
        return false;
    const long long stamp = l_StampMs[port];
    if (stamp == 0 || nowMs() - stamp > kFreshMs)
        return false;
    value = l_Value[port];
    return true;
}

CORE_EXPORT void CoreApplySsb64HelperVideoSettings(void)
{
    CoreSettingsSetValue(std::string("Video-GLideN64"), std::string("ShowFPS"), false);

    // GLideN64 here reads its own GLideN64.ini (GLideNUI) over that: its
    // counters off there too, whatever an earlier run saved.
    const std::filesystem::path ini = CoreGetUserConfigDirectory() / "GLideN64.ini";
    std::ifstream in(ini);
    if (!in)
        return;
    std::vector<std::string> lines;
    std::string line;
    bool changed = false;
    while (std::getline(in, line))
    {
        for (const char* key : { "onScreenDisplay\\showFPS=", "onScreenDisplay\\showVIS=", "onScreenDisplay\\showPercent=",
                                 "onScreenDisplay\\showInternalResolution=", "onScreenDisplay\\showRenderingResolution=",
                                 "onScreenDisplay\\showStatistics=" })
        {
            const std::string k(key);
            if (line.rfind(k, 0) == 0 && line != k + "0")
            {
                line = k + "0";
                changed = true;
            }
        }
        lines.push_back(line);
    }
    in.close();
    if (!changed)
        return;
    std::ofstream out(ini, std::ios::trunc);
    for (const std::string& l : lines)
        out << l << "\n";
}

static std::atomic<int64_t> l_StartSince{ 0 };
static std::atomic<int64_t> l_StartSeen{ 0 };

static int64_t external_now_ms(void)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// A held key repeats, letting go for an instant each time: a gap under
// 200 ms still counts as held.
CORE_EXPORT void CoreNoteLocalButtons(uint32_t value)
{
    if ((value & 0x0010u) == 0) // BUTTONS.START_BUTTON
        return;
    const int64_t now = external_now_ms();
    if (now - l_StartSeen.load() > 200)
        l_StartSince = now;
    l_StartSeen = now;
}

CORE_EXPORT int CoreGetStartHeldMs(void)
{
    const int64_t now = external_now_ms();
    if (now - l_StartSeen.load() > 200)
        return 0;
    return static_cast<int>(now - l_StartSince.load());
}
