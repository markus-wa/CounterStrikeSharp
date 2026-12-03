using CounterStrikeSharp.API.Core.Bindings;
using CounterStrikeSharp.API.Modules.Utils;

namespace CounterStrikeSharp.API.Core;

public partial class CPlayerPawnComponent
{
    /// <exception cref="EngineFeatureUnavailableException">Engine Feature <c>cssharp.player/services-pawn</c> is disabled</exception>
    public PointerTo<CBasePlayerPawn> Pawn => new PointerTo<CBasePlayerPawn>(this.Handle + PawnOffset(EngineFeatures.Current));

    // From the Resolution Report: the schema-derived offset of the pawn pointer (Layout Check).
    internal static int PawnOffset(EngineFeatureSet features) =>
        features.GetOffset(ManagedEngineFeatures.PlayerServicesPawn, ManagedEngineFeatures.Layouts.PawnComponentPawn);
}