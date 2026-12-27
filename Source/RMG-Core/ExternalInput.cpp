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
#include "m64p/api/m64p_debugger.h"
#include "m64p/Api.hpp"
#include "Emulation.hpp"

#include <fstream>
#include <string>
#include <vector>
#include <utility>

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
    // No frame counter or other numbers over the match.
    const std::string section = "Video-GLideN64";
    CoreSettingsSetValue(section, std::string("ShowFPS"), false);

    // GLideN64 here reads its own GLideN64.ini (GLideNUI) over that: the
    // same there, whatever an earlier run saved.
    const std::pair<const char*, const char*> wanted[] = {
        { "onScreenDisplay\\showFPS=", "0" },
        { "onScreenDisplay\\showVIS=", "0" },
        { "onScreenDisplay\\showPercent=", "0" },
        { "onScreenDisplay\\showInternalResolution=", "0" },
        { "onScreenDisplay\\showRenderingResolution=", "0" },
        { "onScreenDisplay\\showStatistics=", "0" },
    };
    const std::filesystem::path ini = CoreGetUserConfigDirectory() / "GLideN64.ini";
    std::ifstream in(ini);
    if (!in)
        return;
    std::vector<std::string> lines;
    std::string line;
    bool changed = false;
    while (std::getline(in, line))
    {
        for (const auto& [key, value] : wanted)
        {
            const std::string k(key);
            if (line.rfind(k, 0) == 0 && line != k + value)
            {
                line = k + value;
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

// Smash 64's current screen (gSCManagerSceneData.scene_curr, 0x800A4AD0 in
// the US game, and in Smash Remix, which is built on it); -1 without a game.
CORE_EXPORT int CoreGetSsb64Scene(void)
{
    using get_pointer_t = void* (*)(m64p_dbg_memptr_type);
    static get_pointer_t getPointer = nullptr;
    if (getPointer == nullptr && m64p::Core.IsHooked())
        getPointer = reinterpret_cast<get_pointer_t>(CoreGetLibrarySymbol(m64p::Core.GetHandle(), "DebugMemGetPointer"));
    if (getPointer == nullptr || !CoreIsEmulationRunning())
        return -1;
    const uint8_t* rdram = static_cast<const uint8_t*>(getPointer(M64P_DBG_PTR_RDRAM));
    if (rdram == nullptr)
        return -1;
    // RDRAM is kept in 32-bit words, so each byte sits at its address ^ 3.
    return rdram[0x000A4AD0u ^ 3u];
}
