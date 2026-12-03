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

// The SDK symbols the core used to link from the static libraries interfaces.a and mathlib.a, which are no longer
// linked: their objects imported tier0 (Plat_ExitProcess, GetCPUInformation) and exported every SDK global they
// define. Only what our code and the compiled SDK code reference is defined here, with the SDK's declarations.

#include <cstring>

#include "interfaces/interfaces.h"
#include "mathlib/mathlib.h"
#include "tier0/interface.h"

#include "core/angle_math.h"

// interfaces.a

ICvar* g_pCVar = nullptr;
IGameResourceService* g_pGameResourceServiceServer = nullptr;
INetworkServerService* g_pNetworkServerService = nullptr;
ISource2GameEntities* g_pSource2GameEntities = nullptr;

static InterfaceReg* s_pInterfaceRegs = nullptr;

InterfaceReg::InterfaceReg(InstantiateInterfaceFn fn, const char* pName) : m_CreateFn(fn), m_pName(pName), m_pNext(s_pInterfaceRegs)
{
    s_pInterfaceRegs = this;
}

// Exported: Metamod finds the plugin through it (PLUGIN_EXPOSE registers it with InterfaceReg).
void* CreateInterface(const char* pName, int* pReturnCode)
{
    for (InterfaceReg* pCur = s_pInterfaceRegs; pCur; pCur = pCur->m_pNext)
    {
        if (strcmp(pCur->m_pName, pName) == 0)
        {
            if (pReturnCode) *pReturnCode = IFACE_OK;
            return pCur->m_CreateFn();
        }
    }
    if (pReturnCode) *pReturnCode = IFACE_FAILED;
    return nullptr;
}

// mathlib.a

const Vector vec3_origin(0, 0, 0);
const Quaternion quat_identity(0, 0, 0, 1);

void MatrixInitialize(matrix3x4_t& mat, const Vector& vecOrigin, const Vector& vecXAxis, const Vector& vecYAxis, const Vector& vecZAxis)
{
    const Vector* columns[] = { &vecXAxis, &vecYAxis, &vecZAxis, &vecOrigin };
    for (int column = 0; column < 4; column++)
    {
        mat[0][column] = columns[column]->x;
        mat[1][column] = columns[column]->y;
        mat[2][column] = columns[column]->z;
    }
}

void AngleVectors(const QAngle& angles, Vector* forward)
{
    counterstrikesharp::anglemath::AngleVectors(angles.Base(), forward->Base(), nullptr, nullptr);
}

void AngleVectors(const QAngle& angles, Vector* forward, Vector* right, Vector* up)
{
    counterstrikesharp::anglemath::AngleVectors(angles.Base(), forward ? forward->Base() : nullptr, right ? right->Base() : nullptr,
                                                up ? up->Base() : nullptr);
}

void VectorAngles(const Vector& forward, QAngle& angles) { counterstrikesharp::anglemath::VectorAngles(forward.Base(), angles.Base()); }

void VectorAngles(const Vector& forward, const Vector& pseudoup, QAngle& angles)
{
    counterstrikesharp::anglemath::VectorAngles(forward.Base(), pseudoup.Base(), angles.Base());
}
