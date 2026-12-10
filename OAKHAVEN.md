# Oakhaven changes to Canary

This fork (tm-wkb/canary-oakhaven) is Canary for Oakhaven, Tyler's private family world
(tm-wkb/oakhaven). It follows upstream `opentibiabr/canary` and keeps changes small and listed here.

| Branch | Image | What |
| --- | --- | --- |
| `oakhaven/base` | `ghcr.io/tm-wkb/canary-oakhaven:base` | Upstream at `666a60f6` (the build Oakhaven ran before), plus only `.github/workflows/oakhaven-image.yml` |
| `oakhaven/bot-session` | `ghcr.io/tm-wkb/canary-oakhaven:bot-session` | `base` + the AI adventurer engine change below |

## AI adventurer engine change (`oakhaven/bot-session`)

Approved by Tyler, 2026-12-09. Reason (from oakhaven `docs/ai-adventurers.md`): Oakhaven's AI
adventurers must be real characters (party and guild members, duel opponents, house owners), and
Canary has no way to log a character in without a game client. Everything above this (behavior,
rules, talking to the AI brain) is Lua in Oakhaven's datapack.

- **`Game.createBotPlayer(name)`** — loads an existing character and places it in the world with
  no client attached. Canary already supports that state: it is what happens when a player's
  connection drops while they stay in the game. Login scripts run as for any player.
- **`Player:isOakhavenBot()`**; such players are exempt from the idle kick (`player.cpp` onThink) and from the ping timeout (`Player::sendPing`), which would otherwise clear their attack target every 5 seconds and log them out after 60. `Player::canSee` uses the normal creature view range for them (it needs a client otherwise), and the depot locker no longer assumes a client.
- **`Player:botWalkTo(position[, minDist, maxDist, maxSearchDist])`** — path-finds and auto-walks.
- **`Game.oakhavenHttpPost(url, json[, timeoutMs])` / `Game.oakhavenHttpResult(id)`** — a
  non-blocking HTTP POST on the shared thread pool (`src/server/network/oakhaven/`), so Lua can
  ask the AI brain service for decisions without ever pausing the game loop. Bounded: 64 requests
  in flight, 64 KiB responses, 30 s timeout. Workers capture only values and a `shared_ptr` to
  the result store.
- **`Player:takeHeardLines()`** — what an AI adventurer heard players say nearby since the last call (say, whisper, yell, and private messages sent to them; at most 20 kept), so it can join conversations without players starting every line with its name. Added 2026-12-09 at Tyler's request (AIs should engage when people come near). Players without the bot flag are unaffected.
- **Party and guild chat for AI adventurers** (approved by Tyler 2026-12-10, after testing on branch `oakhaven/party-chat`; now part of `oakhaven/bot-session`) — `Player::sendToChannel` used to drop every channel message for a player without a client, so an AI adventurer in a party never heard party chat (Tyler: AIs didn't answer in party chat). Now, for AI adventurers only, party and guild channel lines are kept with their heard lines, and `takeHeardLines()` marks them with `channel = CHANNEL_PARTY` or `CHANNEL_GUILD`. Players with a client are unchanged. Speaking into party chat needs no engine change (the datapack sends the line to each member with `Player:sendChannelMessage`).
- Logging an AI adventurer out uses the existing `player:remove()`.

Files: `src/creatures/players/player.{hpp,cpp}`, `src/lua/functions/core/game/game_functions.{hpp,cpp}`,
`src/lua/functions/creatures/player/player_functions.{hpp,cpp}`, `src/server/network/oakhaven/*`,
`src/server/CMakeLists.txt`, `vcproj/canary.vcxproj`.
