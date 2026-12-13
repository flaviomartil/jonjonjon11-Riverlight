# Build the public game

Use Windows x64, PowerShell 7, Visual Studio 2022 with the C++ game tools and Windows SDK, and Unreal Engine **5.8.2 CL 56702186** with Templates and Feature Packs installed. The reference build used MSVC 14.44.35207 and Windows SDK 10.0.22621.0. Read [the dependency notes](../THIRD_PARTY.md).

## From a fresh checkout

```powershell
git clone https://github.com/jonjonjon11/Riverlight.git
Set-Location Riverlight
pwsh -NoProfile -File ./Tools/RestoreTemplateAssets.ps1
pwsh -NoProfile -File ./Tools/RestoreTemplateAssets.ps1 -CheckOnly
pwsh -NoProfile -File ./Tools/BuildNeonSiege.ps1 -Configuration Development
```

If your install is elsewhere, pass `-EngineRoot 'D:\Epic\UE_5.8'` to both scripts. The restore step checks the hashes before copying files, refuses to overwrite edited dependencies and can be repeated safely. Build with this checkout's editor closed. Each build gets a fresh directory in `Builds`. For a release candidate use `-Configuration Shipping`. The build verifies five cooked exports and writes `Evidence/stage-receipt.json`. There is no requirement for a hosted AI account, a model key, a private avatar pack or an external service to run the game.

## Try a lesson

Run `PLAY-NEON-SIEGE.cmd` from the archive. In the quiet arrival area at Current Exchange, press **Enter** for the Jump Lab. Pick a flat landing. Predict what will change if you take a running start. Jump with **Space**, land, then hold **W** and jump again. Compare the peak above takeoff, horizontal displacement and time in the air. Measurements come from the game character in metres and game seconds. Movement assists and virtual gravity affect the result. Press **Enter** to leave the lesson.

## Meet on a trusted network

From a packaged archive, open PowerShell in the archive root. One person runs the first command. Other players run the second, replacing the example address with the host's address shared privately. Everyone should run the same build.

```powershell
.\Windows\RiverlightUnreal.exe -nohmd -RiverlightHost -port=7777
.\Windows\RiverlightUnreal.exe -nohmd -RiverlightJoin=127.0.0.1:7777
```

The example joins a host on the same machine. Host mode starts a UDP listen server. For a machine-only test add `-MULTIHOME=127.0.0.1` to the host. A host and one to three guests walk to their own labelled pads, then all press **F** or **X / Square** within four seconds. The server checks contact and clears the votes when the group changes. **F10** leaves the drill. The host leaving ends the session.

This is an experimental trusted-group mode. Unreal login metadata may reveal a device or local username to the host. There is no public matchmaking, verified identity, admission code or moderation service in this native preview. Keep personal addresses and raw logs out of public issues. Do not expose a home machine to the internet. A classroom or open server needs separate access controls, reporting, safeguarding and network tests. Only the drill is shared. Solo systems have their own state.
