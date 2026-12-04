/*
 *  This file is part of CounterStrikeSharp.
 *  CounterStrikeSharp is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  CounterStrikeSharp is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with CounterStrikeSharp.  If not, see <https://www.gnu.org/licenses/>. *
 */

#pragma once

// The SDK's AngleVectors and VectorAngles, which the core used to take from mathlib.a (core/sdk_static_libs.cpp wraps
// them in the SDK signatures). Same operations in the same order as mathlib_base, so results are bit-identical where
// the compiler emits the same instructions. Pure (no SDK types), so tests/native covers them.
// shortcut: bit-identity checked on Linux x86-64 only; on Windows (sin/cos, MSVC /fp mode) results may differ from
// mathlib.lib in the last bits, compare there once a Windows test or e2e run exists.
// Angles are {pitch, yaw, roll} in degrees, vectors {x, y, z}.
namespace counterstrikesharp::anglemath {

// Any output may be null.
void AngleVectors(const float* angles, float* forward, float* right, float* up);
void VectorAngles(const float* forward, float* angles);
void VectorAngles(const float* forward, const float* pseudoUp, float* angles);

} // namespace counterstrikesharp::anglemath
