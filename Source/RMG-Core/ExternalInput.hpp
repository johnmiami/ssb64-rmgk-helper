/*
 * Rosalie's Mupen GUI - https://github.com/Rosalie241/RMG
 *  Copyright (C) 2020-2025 Rosalie Wanders <rosalie@mailbox.org>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 3.
 *  You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>.
 */
#ifndef CORE_EXTERNALINPUT_HPP
#define CORE_EXTERNALINPUT_HPP

#include <cstdint>

// SSB64 Online helper mode: a controller read by another program (the game,
// which reads every kind of controller with the player's own mapping) and
// handed in over the bridge. `value` is laid out as mupen64plus's BUTTONS:
// the buttons in the low 16 bits, then the stick's X and Y as signed bytes.
// The input plugin merges it into what it reads itself (the keyboard).
void CoreSetExternalInput(int port, uint32_t value);

// The external value for `port`, if one arrived in the last second.
bool CoreGetExternalInput(int port, uint32_t& value);

// SSB64 Online helper mode's video settings: no frame counter over the game.
void CoreApplySsb64HelperVideoSettings(void);

// The buttons the match last read for the local player (input plugin, every
// read), and how long Start has been held in them (0 if it isn't).
void CoreNoteLocalButtons(uint32_t value);
int CoreGetStartHeldMs(void);

// Smash 64's current screen in the running match (22 is a VS match), -1 if
// there is none.
int CoreGetSsb64Scene(void);

#endif // CORE_EXTERNALINPUT_HPP
