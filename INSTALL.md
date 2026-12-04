# Installation

1. Download and install Metamod:Source for CS2. Detailed instructions can be found [here](https://cs2.poggu.me/metamod/installation/).
2. Download the latest release of CounterStrikeSharp from [here](https://github.com/roflmuffin/CounterStrikeSharp/actions/workflows/cmake-single-platform.yml).
   - If this is your first time installing, you will need to download the `with-runtime` version. This includes the .NET runtime, which is required to run the plugin.
   - Subsequent upgrades will not require the runtime, unless a version bump of the .NET runtime is required (i.e. from 7.0.x to 8.0.x).
   - Depending on the os you might also either need to install `libicu` / `icu-libs` / `libicu-dev` using your package manager for .NET to run or setting `DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=true` in your servers environment variables. You can find more infos about that [here](https://github.com/dotnet/runtime/blob/main/docs/design/features/globalization-invariant-mode.md#enabling-the-invariant-mode)
3. Extract the `addons` folder to the `/csgo/` directory of the dedicated server.
4. Start the server. If everything is working correctly, you should see a message in the console that says `CounterStrikeSharp.API Loaded Successfully.`

## Proxy Mode (Linux, optional)

The steps above install CounterStrikeSharp in Plugin Mode, loaded by Metamod. On Linux it can also run in Proxy Mode, through its own Proxy, so that a broken Metamod core no longer takes it down. The package already contains the Proxy; Proxy Mode starts only once you add `Game	csgo/addons/counterstrikesharp/proxy` to `gameinfo.gi` (below Metamod's line if Metamod is installed). Exact placement, rollback, game updates, `-css_fail_closed` and hosting panels: see [Proxy Mode](https://docs.cssharp.dev/docs/guides/getting-started.html#proxy-mode-linux-optional) in the docs.
