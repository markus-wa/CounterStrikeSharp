#include "core/log.h"
#include "scripting/script_engine.h"
#include "scripting/autonative.h"
#include "scripting/engine_feature_natives.h"

#include "core/customhudlayout.h"

namespace counterstrikesharp {

// The layout argument, or nullptr after raising a native error (null layout, or a schema field it needs is missing).
static CCSCustomHudLayout* GetCustomHudLayout(ScriptContext& scriptContext)
{
    auto pCustomHudLayout = scriptContext.GetArgument<CCSCustomHudLayout*>(0);

    if (!pCustomHudLayout)
    {
        scriptContext.ThrowNativeError("CCSCustomHudLayout is null");
        return nullptr;
    }

    if (auto missing = CCSCustomHudLayout::FindMissingSchemaField())
    {
        scriptContext.ThrowNativeError("Schema field %s not found", missing);
        return nullptr;
    }

    return pCustomHudLayout;
}

// The controller argument's player slot, -1 (the global layout state) for none; nullopt after raising the native error
// while cssharp.entity/lookup is disabled.
static std::optional<int> GetPlayerSlot(ScriptContext& scriptContext, int argument)
{
    auto pController = scriptContext.GetArgument<CEntityInstance*>(argument);
    if (!pController) return -1;

    const auto layout = RequireEntityLayout(scriptContext);
    if (!layout) return std::nullopt;
    return entities::HandleOf(*layout, pController).GetEntryIndex() - 1;
}

void SetHasClass(ScriptContext& scriptContext)
{
    auto pCustomHudLayout = GetCustomHudLayout(scriptContext);
    if (!pCustomHudLayout) return;

    auto szPanelId = scriptContext.GetArgument<const char*>(1);
    auto szClassName = scriptContext.GetArgument<const char*>(2);
    auto bHasClass = scriptContext.GetArgument<bool>(3);

    pCustomHudLayout->SetHasClass(szPanelId, szClassName, bHasClass);
}

void SetHasClassForPlayer(ScriptContext& scriptContext)
{
    auto pCustomHudLayout = GetCustomHudLayout(scriptContext);
    if (!pCustomHudLayout) return;

    const auto playerSlot = GetPlayerSlot(scriptContext, 1);
    if (!playerSlot) return;
    auto szPanelId = scriptContext.GetArgument<const char*>(2);
    auto szClassName = scriptContext.GetArgument<const char*>(3);
    auto bHasClass = scriptContext.GetArgument<bool>(4);

    pCustomHudLayout->SetHasClass(szPanelId, szClassName, bHasClass, *playerSlot);
}

void SetDialogVariableString(ScriptContext& scriptContext)
{
    // Builds a dialog variable string with the game's vtable (an RTTI Binding of this Engine Feature).
    if (!RequireEngineFeature(scriptContext, bindings::features::UiCustomHudLayout)) return;
    auto pCustomHudLayout = GetCustomHudLayout(scriptContext);
    if (!pCustomHudLayout) return;

    auto szPanelId = scriptContext.GetArgument<const char*>(1);
    auto szVariableName = scriptContext.GetArgument<const char*>(2);
    auto szValue = scriptContext.GetArgument<const char*>(3);

    pCustomHudLayout->SetDialogVariableString(szPanelId, szVariableName, szValue);
}

void SetDialogVariableStringForPlayer(ScriptContext& scriptContext)
{
    // Builds a dialog variable string with the game's vtable (an RTTI Binding of this Engine Feature).
    if (!RequireEngineFeature(scriptContext, bindings::features::UiCustomHudLayout)) return;
    auto pCustomHudLayout = GetCustomHudLayout(scriptContext);
    if (!pCustomHudLayout) return;

    const auto playerSlot = GetPlayerSlot(scriptContext, 1);
    if (!playerSlot) return;
    auto szPanelId = scriptContext.GetArgument<const char*>(2);
    auto szVariableName = scriptContext.GetArgument<const char*>(3);
    auto szValue = scriptContext.GetArgument<const char*>(4);

    pCustomHudLayout->SetDialogVariableString(szPanelId, szVariableName, szValue, *playerSlot);
}

void SetInputCaptureEnabled(ScriptContext& scriptContext)
{
    auto pCustomHudLayout = GetCustomHudLayout(scriptContext);
    if (!pCustomHudLayout) return;

    const auto playerSlot = GetPlayerSlot(scriptContext, 1);
    if (!playerSlot) return;
    auto bEnable = scriptContext.GetArgument<bool>(2);

    pCustomHudLayout->SetInputCaptureEnabled(bEnable, *playerSlot);
}

bool IsInputCaptureEnabled(ScriptContext& scriptContext)
{
    auto pCustomHudLayout = GetCustomHudLayout(scriptContext);
    if (!pCustomHudLayout) return false;

    const auto playerSlot = GetPlayerSlot(scriptContext, 1);
    if (!playerSlot) return false;

    return pCustomHudLayout->IsInputCaptureEnabled(*playerSlot);
}

REGISTER_NATIVES(customhud, {
    ScriptEngine::RegisterNativeHandler("SET_HAS_CLASS", SetHasClass);
    ScriptEngine::RegisterNativeHandler("SET_HAS_CLASS_FOR_PLAYER", SetHasClassForPlayer);

    ScriptEngine::RegisterNativeHandler("SET_DIALOG_VARIABLE_STRING", SetDialogVariableString);
    ScriptEngine::RegisterNativeHandler("SET_DIALOG_VARIABLE_STRING_FOR_PLAYER", SetDialogVariableStringForPlayer);

    ScriptEngine::RegisterNativeHandler("SET_INPUT_CAPTURE_ENABLED", SetInputCaptureEnabled);
    ScriptEngine::RegisterNativeHandler("IS_INPUT_CAPTURE_ENABLED", IsInputCaptureEnabled);
})
} // namespace counterstrikesharp
