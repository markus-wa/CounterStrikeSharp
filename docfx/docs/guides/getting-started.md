---
title: Getting Started
description: How to get started installing & using CounterStrikeSharp.
---

# Getting Started

In this guide you will learn how to install CounterStrikeSharp onto your vanilla Counter-Strike 2 server. `CounterStrikeSharp` uses `Metamod:Source` as its main way of communicating with the game server, so both frameworks will need to be installed.

If you're more of a visual person, here is a <a href="https://www.youtube.com/watch?v=FlsKzStHJuY" target="_blank">Youtube video</a> that covers everything.

## Prerequisites
- <a href="https://www.metamodsource.net/downloads.php/?branch=master" target="_blank">Metamod: Source 2.X Dev Build</a> — build 1467 or newer, with KHook support
- <a href="https://github.com/roflmuffin/CounterStrikeSharp/releases" target="_blank">CounterStrikeSharp With Runtime</a>

## Installing Metamod

1. Extract Metamod and copy the `/addons/` directory to `/game/csgo/`.
2. Inside `/game/csgo/`, locate `gameinfo.gi`.
3. Create a new line underneath `Game_LowViolence    csgo_lv` and add `Game    csgo/addons/metamod`.
4. Restart your game server.

Your `gameinfo.gi` should look like <a href="../../images/gameinfogi-example.png" target="_blank">this</a>. Type `meta list` in your server console to see if Metamod is loaded.

## Installing CounterStrikeSharp

1. Extract CounterStrikeSharp and copy the `/addons/` directory to `/game/csgo/`.
2. Restart your game server.

Running the command `meta list` in the console should show 1 plugin loaded 🎉

```shell
meta list
Listing 1 plugin:
  [01] CounterStrikeSharp (0.1.0) by Roflmuffin
```

> [!CAUTION]
> For Windows servers, you must have <a href="https://aka.ms/vs/17/release/vc_redist.x64.exe" target="_blank">Visual Studio Redistributables</a> installed otherwise CounterStrikeSharp will not work.

## Upgrading CounterStrikeSharp

To upgrade CounterStrikeSharp you simply need to download the latest release and copy it to your server, the same as the original installation. 

CounterStrikeSharp is designed in a way where your configuration files will not be overwritten if you do this. As CounterStrikeSharp is already installed, you may download the non `with-runtime` build, but you will need to ensure your .NET runtime is up-to-date yourself. 

## Proxy Mode (Linux, optional)

By default CounterStrikeSharp runs in **Plugin Mode**: Metamod loads it as a Metamod plugin, as installed above. On Linux it can instead run in **Proxy Mode**: CounterStrikeSharp's own Proxy (`addons/counterstrikesharp/proxy/bin/linuxsteamrt64/libserver.so`) loads the game server and CounterStrikeSharp itself, so a broken Metamod core no longer takes CounterStrikeSharp down. Metamod and its plugins keep working next to it whenever Metamod itself loads. What changes for plugins is on the [Plugin Mode and Proxy Mode](../features/plugin-mode-and-proxy-mode.md) page.

The release package always contains the Proxy, but extracting it changes nothing: Proxy Mode starts only once you add one line to `gameinfo.gi`. Windows servers run in Plugin Mode only.

### Enabling Proxy Mode

1. Install CounterStrikeSharp as above (with or without Metamod).
2. In `/game/csgo/gameinfo.gi`, add this line inside `SearchPaths`:
   ```
   Game	csgo/addons/counterstrikesharp/proxy
   ```
   - **With Metamod:** directly below Metamod's line `Game    csgo/addons/metamod`.
   - **Without Metamod:** where Metamod's line would go, directly above `Game    csgo`.
3. Restart your game server.

With Metamod, `SearchPaths` then starts like this:

```
		SearchPaths
		{
			Game_LowViolence	csgo_lv // Perfect World content override

			Game	csgo/addons/metamod
			Game	csgo/addons/counterstrikesharp/proxy
			Game	csgo
			Game	core
```

> [!WARNING]
> Never put the CounterStrikeSharp line above Metamod's. The server then loads the Proxy instead of Metamod: CounterStrikeSharp runs, but Metamod and all Metamod plugins do not load. CounterStrikeSharp logs a warning about it at startup (`gameinfo=above_metamod`).

In Proxy Mode the console shows `[CounterStrikeSharp] Proxy Mode: CounterStrikeSharp core started`. Under Metamod, `meta list` still lists CounterStrikeSharp: that is the Bootstrap, which hands Metamod's API to CounterStrikeSharp.

> [!NOTE]
> Files the server writes (SourceTV demos, `writeid`'s `cfg/banned_user.cfg`) go to `csgo/` in both modes; in Proxy Mode the console line `[CounterStrikeSharp] Proxy Mode: default write path: .../csgo/` confirms it at startup. Only `console.log` from `-condebug` is written to the directory of the first `Game` line, because the server opens it before any add-on loads: `csgo/addons/metamod/` whenever Metamod is installed (in Plugin Mode too), `csgo/addons/counterstrikesharp/proxy/` in Proxy Mode without Metamod.

### Which mode am I in?

At every start CounterStrikeSharp logs one line with the active mode, whether Metamod is loaded, where its `gameinfo.gi` line sits relative to Metamod's, and why, for example:

```
CSSharp: Loader status: mode=proxy metamod=yes gameinfo=below_metamod proxy_abi=4 core_abi=4: the Proxy runs the core, Metamod loaded and handed over its API
```

Panels and scripts can read the same facts from `game/csgo/addons/counterstrikesharp/status/loader.json` (under the `+css_basepath` directory instead, if you set one), replaced at every start:

| Field | Values |
| --- | --- |
| `mode` | `plugin`, `proxy`, or `none` (the Proxy could not start CounterStrikeSharp) |
| `metamod_loaded` | `true`, `false`, or `null` (unknown) |
| `gameinfo_line` | `absent`, `no_metamod_line`, `above_metamod`, `below_metamod`, or `null` (not read) |
| `reason` | why, as in the log line |
| `proxy_abi_version`, `core_abi_version` | numbers, or `null` |
| `time` | when it was written, in Unix seconds |

If the file is missing, or its `time` is older than the server's start, nothing reported this start: CounterStrikeSharp did not load at all (for example, neither its line nor Metamod's is in `gameinfo.gi`, or it failed before it could report), and an old file describes an earlier start. The status tells how CounterStrikeSharp was loaded, not that it then started: `CounterStrikeSharp.API Loaded Successfully.` in the console does. Plugins can check `Server.HostMode` (see [Plugin Mode and Proxy Mode](../features/plugin-mode-and-proxy-mode.md)).

### Rolling back

Remove the line and restart. With Metamod, CounterStrikeSharp runs in Plugin Mode again; without Metamod, the server runs without CounterStrikeSharp. Nothing else needs undoing.

### After a game update

CS2 updates often overwrite `gameinfo.gi`, which removes both Metamod's line and CounterStrikeSharp's. CounterStrikeSharp falls back on its own:

- If you restore only Metamod's line, CounterStrikeSharp runs in Plugin Mode.
- Without Metamod, the server runs without CounterStrikeSharp until you add the line back.

Add the CounterStrikeSharp line again to return to Proxy Mode.

### When CounterStrikeSharp fails to load

If the Proxy cannot load or start CounterStrikeSharp (core missing, of another version, or failing to start), it fails open: it logs `[CounterStrikeSharp] Proxy Mode: CounterStrikeSharp is not loaded, the server runs without it:` with the reason, writes `mode` `none` to `loader.json`, and the server keeps running without CounterStrikeSharp. If the core is missing or of another version, the server then also writes its files (SourceTV demos, `cfg/banned_user.cfg`) into `csgo/addons/counterstrikesharp/proxy/`, because the core is what moves the default write path back to `csgo/`.

Servers that must never run without their plugins, such as tournament servers, can add `-css_fail_closed` to the server command line. It is a switch without a value: write it with `-`, not `+`, and note that `-css_fail_closed 0` still turns it on. The Proxy then logs `[CounterStrikeSharp] Proxy Mode: CounterStrikeSharp is not loaded and -css_fail_closed is set, stopping the server:` with the reason, and the server exits with code 1 before any map loads.

Only the Proxy reads `-css_fail_closed`, so it protects only while CounterStrikeSharp's line is in `gameinfo.gi`. Plugin Mode ignores it, and after a game update removed the line the server starts in Plugin Mode (with Metamod) or without CounterStrikeSharp (without Metamod) regardless. Check the active mode after every update (see [Which mode am I in?](#which-mode-am-i-in)).

### Hosting panels

Many hosting panels (for example Pterodactyl eggs) replace or patch `gameinfo.gi` when the server starts or updates.

- If your panel adds Metamod's line on start, add CounterStrikeSharp's line in the same start script, **after** the Metamod step, so it lands below Metamod's line. Otherwise every update drops the server back to Plugin Mode.
- If you cannot change the start script or `gameinfo.gi`, stay in Plugin Mode.

This snippet adds the line once, below Metamod's line if there is one, otherwise above `Game csgo`. Run it from the server's install directory (the one containing `game/`), after the panel's Metamod step:

```shell
gi=game/csgo/gameinfo.gi
if ! grep -q 'csgo/addons/counterstrikesharp/proxy' "$gi"; then
  if grep -q 'csgo/addons/metamod' "$gi"; then
    sed -i 's|^\([[:space:]]*\)Game\([[:space:]]\+\)csgo/addons/metamod\([[:space:]]*\)$|&\n\1Game\2csgo/addons/counterstrikesharp/proxy\3|' "$gi"
  else
    sed -i 's|^\([[:space:]]*\)Game\([[:space:]]\+\)csgo\([[:space:]]*\)$|\1Game\2csgo/addons/counterstrikesharp/proxy\3\n&|' "$gi"
  fi
fi
```

## Troubleshooting

- If this is your first time installing, you **MUST** download the `with-runtime` version. This includes a copy of the .NET runtime, which is required to run the plugin.
- Depending on your OS you might also either need to install `libicu` / `icu-libs` / `libicu-dev` using your package manager for .NET to run.
- If you get `Unknown Command` when typing `meta list` into your console, double-check the folders are copied over correctly and that your `gameinfo.gi` file is correctly modified.

Your folder structure should look like this:

```shell
<server_path>/game/csgo/addons > tree -L 2
addons
├── counterstrikesharp
│   ├── api
│   ├── bin
│   ├── dotnet
│   ├── plugins
│   ├── gamedata
│   └── proxy
│
├── metamod
│   ├── bin
│   ├── counterstrikesharp.vdf
│   ├── metaplugins.ini
│   └── README.txt
├── metamod.vdf
└── metamod_x64.vdf
```
