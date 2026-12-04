// Own AngleVectors/VectorAngles (core/angle_math) against the SDK's mathlib.a, which they replace. The expected values
// were printed by mathlib.a's AngleVectors and VectorAngles (hl2sdk-cs2 lib/linux64) for these inputs; on Linux the
// own functions matched it bit for bit on 2M random inputs per function. Compared within a tolerance here because
// VectorAngles goes through libm's atan2f and the CPU's rsqrtss approximation.
#include <doctest.h>

#include "core/angle_math.h"

using namespace counterstrikesharp::anglemath;

namespace {
struct Vec3
{
    float v[3];
};

void CheckVec(const float* actual, const Vec3& expected)
{
    for (int i = 0; i < 3; i++)
    {
        CAPTURE(i);
        CHECK(actual[i] == doctest::Approx(expected.v[i]).epsilon(1e-5));
    }
}
} // namespace

TEST_CASE("AngleVectors matches the SDK's mathlib")
{
    struct Case
    {
        Vec3 angles, forward, right, up;
    };
    const Case cases[] = {
        { { 0, 0, 0 }, { 1, 0, -0.f }, { 0, -1, -0.f }, { 0, 0, 1 } },
        { { 0, 90, 0 }, { -4.37113883e-08f, 1, -0.f }, { 1, 4.37113883e-08f, -0.f }, { 0, 0, 1 } },
        { { -45, 30, 0 },
          { 0.612372398f, 0.353553385f, 0.707106769f },
          { 0.5f, -0.866025388f, -0.f },
          { -0.612372398f, -0.353553385f, 0.707106769f } },
        { { 30, -120, 15 },
          { -0.433012754f, -0.75f, -0.5f },
          { -0.771811485f, 0.595034897f, -0.224143863f },
          { -0.465625346f, -0.288848579f, 0.836516261f } },
        { { 89, 45, -60 },
          { 0.0123406984f, 0.0123406984f, -0.99984771f },
          { 0.965832531f, 0.258725822f, 0.0151142078f },
          { -0.258872926f, 0.96587199f, 0.00872619078f } },
        { { 10, 370, 200 },
          { 0.969846249f, 0.171010196f, -0.173648179f },
          { -0.104687139f, 0.935729682f, 0.336824089f },
          { -0.220088124f, 0.308488876f, -0.925416529f } },
    };
    for (const auto& c : cases)
    {
        CAPTURE(c.angles.v[0]);
        CAPTURE(c.angles.v[1]);
        CAPTURE(c.angles.v[2]);
        float forward[3], right[3], up[3];
        AngleVectors(c.angles.v, forward, right, up);
        CheckVec(forward, c.forward);
        CheckVec(right, c.right);
        CheckVec(up, c.up);

        float forwardOnly[3];
        AngleVectors(c.angles.v, forwardOnly, nullptr, nullptr);
        CheckVec(forwardOnly, c.forward);
    }
}

TEST_CASE("VectorAngles matches the SDK's mathlib")
{
    struct Case
    {
        Vec3 forward, angles;
    };
    const Case cases[] = {
        { { 1, 0, 0 }, { 0, 0, 0 } },
        { { 0, 0, 1 }, { 270, 0, 0 } },
        { { 0, 0, -1 }, { 90, 0, 0 } },
        { { -1, -1, 0 }, { 0, 225, 0 } },
        { { 0.5f, -0.5f, 0.7071f }, { 315.000275f, 315, 0 } },
        { { 3, 4, -5 }, { 45, 53.1301003f, 0 } },
    };
    for (const auto& c : cases)
    {
        float angles[3];
        VectorAngles(c.forward.v, angles);
        CheckVec(angles, c.angles);
    }
}

TEST_CASE("VectorAngles with a pseudo-up vector matches the SDK's mathlib")
{
    struct Case
    {
        Vec3 forward, pseudoUp, angles;
    };
    const Case cases[] = {
        { { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 } },
        { { 0, 1, 0 }, { 0, 0, 1 }, { 0, 90, 0 } },
        { { 1, 1, 1 }, { 0, 0, 1 }, { -35.264389f, 45, 0 } },
        { { 0, 0, 1 }, { 1, 0, 0 }, { -90, -180, 0 } }, // gimbal lock: no roll
        { { 3, -4, 2 }, { 0.2f, 0.3f, 0.9f }, { -21.8014088f, -53.1301003f, -4.10279655f } },
    };
    for (const auto& c : cases)
    {
        float angles[3];
        VectorAngles(c.forward.v, c.pseudoUp.v, angles);
        CheckVec(angles, c.angles);
    }
}
