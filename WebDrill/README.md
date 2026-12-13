# Current Exchange for the browser

[Play on the rooftop](https://riverlight-current-exchange-wwze1c.v2.appdeploy.ai/)

This standalone companion explores one idea from Riverlight. Everyone contributes to one team score. Browser rooms and Unreal sessions are separate.

## How to play

1. Start immediately in solo practice. Tap the glowing ring or move with arrow keys or WASD. You can also focus your ring with Tab and press Enter.
2. For a shared game, choose **Play together**, copy the link and send it to one to three friends. Choose **Return to court**. Your friend can open the link in a separate browser tab or on another device.
3. Follow your own symbol. Jade uses a diamond, Amber a triangle, Rose a hexagon and Iris a circle. Land on your ring and wait. You can move off it and try again.
4. Everyone must occupy their own ring at the same time. Five team landings complete the sequence. Anyone can start the next game using **Play again**.
5. Use the exit button to return to solo practice. The speaker button enables optional chimes. Reduced motion follows your device preference.

## Run locally

Use Node.js 24 with npm. From this directory run

```sh
npm ci --ignore-scripts --no-audit --no-fund
npm run dev -- --config local/vite.config.mjs
```

Open [the loopback court](http://127.0.0.1:5173/). Open your invite in another tab on **the same computer** to test cooperation. No platform credentials are needed. Stop the server with Ctrl+C. All local rooms live in memory and disappear on restart.

The default Vite configuration targets AppDeploy, which supplies its own SDK modules. Pass the local configuration for every local launch and build. Keep this development server on loopback. The bundled client needs a running game server for shared play.

## Verify a change

```sh
npx tsc --project local/tsconfig.json
npm run build -- --config local/vite.config.mjs
node local/check.mjs
```

The last command starts an isolated local server and exercises four seats, a rejected fifth join, hidden connection IDs, invalid movement and early replay, five team rounds, duplicate landings, replay and leave. The test shuts down its server. `tests/tests.json` contains separate browser acceptance scenarios.

## Where to contribute

| File | Purpose |
| --- | --- |
| `src/court.ts` | Seeded skyline, mountain layers, blossoms, basalt paving, avatar silhouettes and movement |
| `src/game.ts` | Ring positions, normalized coordinates, player starts, colors and screen layout |
| `src/App.tsx` | Pointer and keyboard input, accessible ring buttons, invite flow, progress and chimes |
| `backend/realtime-subscribers.ts` | Membership, revision checks, shared scoring and room broadcasts |
| `backend/index.ts`, `backend/realtime.ts` | Hosted HTTP routes and disconnect handling |
| `local/` | Development adapters for in-memory records and server-sent events on loopback |

For an introductory change, improve the animated scarves in `src/court.ts` and test the result with reduced motion enabled. For a gameplay change, edit both copies of the pure scoring rules in the frontend and backend, then rerun the room check. The platform builds those two trees separately. Verify keyboard landing, a phone-sized viewport, two distinct room tabs and an abrupt disconnect before proposing changes to movement or membership.

## Hosting and privacy limits

The hosted copy uses AppDeploy's realtime client, database and connection events. Its frontend and backend source correspond to snapshot `1797154981672`. The local adapters, documentation, dependency lock and checks accompany the hosted files in this repository.

The game requests no personal profiles, chat messages or contact lists. It stores a random room key, per-connection identifiers, temporary player positions, round and revision. Snapshots shared with players contain only positions, slots, round and revision. The platform can collect its own service telemetry. Anyone with a room link can join until all four slots are occupied. Share links only with intended partners.

Rooms are intended for small, friendly sessions. There are no user accounts, moderator controls or competitive anti-cheating measures. The service checks the submitted landing position and team occupancy. It does not simulate every intermediate movement. Players see interpolated motion after a landing update arrives. A vacant court resets to round zero. An empty database record may remain. Availability depends on the hosting plan and its quotas.

This browser study uses original procedural graphics and synthesized tones. React and Lucide supply UI components and icons. No Unreal binaries, platform credentials or generated dependency folders are included.
