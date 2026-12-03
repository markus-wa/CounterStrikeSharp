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

#include "core/angle_math.h"

#include <cfloat>
#include <cmath>
#include <numbers>
#include <xmmintrin.h>

namespace counterstrikesharp::anglemath {
namespace {

// mathlib.h DEG2RAD / RAD2DEG (M_PI_F).
float Deg2Rad(float x) { return x * (std::numbers::pi_v<float> / 180.f); }
float Rad2Deg(float x) { return x * (180.f / std::numbers::pi_v<float>); }

// mathlib.h SinCos: x87 fsincos on POSIX, sin/cos on Windows x64.
void SinCos(float radians, float* sine, float* cosine)
{
#if defined(_WIN32)
    *sine = std::sin(radians);
    *cosine = std::cos(radians);
#else
    double c, s;
    __asm__("fsincos" : "=t"(c), "=u"(s) : "0"(static_cast<double>(radians)));
    *sine = static_cast<float>(s);
    *cosine = static_cast<float>(c);
#endif
}

// math_pfns.h FastRSqrt: rsqrtss plus one Newton-Raphson step.
float FastRSqrt(float x)
{
    float r = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_load_ss(&x)));
    return (0.5f * r) * (3.f - (x * r) * r);
}

} // namespace

void AngleVectors(const float* angles, float* forward, float* right, float* up)
{
    float sr, sp, sy, cr, cp, cy;
    SinCos(Deg2Rad(angles[1]), &sy, &cy);
    SinCos(Deg2Rad(angles[0]), &sp, &cp);
    SinCos(Deg2Rad(angles[2]), &sr, &cr);

    if (forward)
    {
        forward[0] = cp * cy;
        forward[1] = cp * sy;
        forward[2] = -sp;
    }
    if (right)
    {
        right[0] = (-1 * sr * sp * cy + -1 * cr * -sy);
        right[1] = (-1 * sr * sp * sy + -1 * cr * cy);
        right[2] = -1 * sr * cp;
    }
    if (up)
    {
        up[0] = (cr * sp * cy + -sr * -sy);
        up[1] = (cr * sp * sy + -sr * cy);
        up[2] = cr * cp;
    }
}

void VectorAngles(const float* forward, float* angles)
{
    float yaw, pitch;
    if (forward[1] == 0 && forward[0] == 0)
    {
        yaw = 0;
        pitch = forward[2] > 0 ? 270 : 90;
    }
    else
    {
        // In double (M_PI), unlike the float Rad2Deg of the pseudo-up overload: mathlib_base does it this way.
        yaw = std::atan2(forward[1], forward[0]) * 180 / std::numbers::pi;
        if (yaw < 0) yaw += 360;

        float tmp = std::sqrt(forward[0] * forward[0] + forward[1] * forward[1]);
        pitch = std::atan2(-forward[2], tmp) * 180 / std::numbers::pi;
        if (pitch < 0) pitch += 360;
    }
    angles[0] = pitch;
    angles[1] = yaw;
    angles[2] = 0;
}

void VectorAngles(const float* forward, const float* pseudoUp, float* angles)
{
    // CrossProduct(pseudoUp, forward, left), then VectorNormalizeFast(left).
    float left[3] = {
        pseudoUp[1] * forward[2] - pseudoUp[2] * forward[1],
        pseudoUp[2] * forward[0] - pseudoUp[0] * forward[2],
        pseudoUp[0] * forward[1] - pseudoUp[1] * forward[0],
    };
    float ool = FastRSqrt(FLT_EPSILON + left[0] * left[0] + left[1] * left[1] + left[2] * left[2]);
    left[0] *= ool;
    left[1] *= ool;
    left[2] *= ool;

    float xyDist = std::sqrt(forward[0] * forward[0] + forward[1] * forward[1]);
    if (xyDist > 0.001f)
    {
        angles[1] = Rad2Deg(std::atan2(forward[1], forward[0]));
        angles[0] = Rad2Deg(std::atan2(-forward[2], xyDist));
        float upZ = (left[1] * forward[0]) - (left[0] * forward[1]);
        angles[2] = Rad2Deg(std::atan2(left[2], upZ));
    }
    else // forward is mostly Z: gimbal lock, no roll
    {
        angles[1] = Rad2Deg(std::atan2(-left[0], left[1]));
        angles[0] = Rad2Deg(std::atan2(-forward[2], xyDist));
        angles[2] = 0;
    }
}

} // namespace counterstrikesharp::anglemath
