# Oakhaven bot login persistence

Bot sessions do not pass through `ProtocolGame::login`. `Player::onPlacedCreature`
must record their successful login timestamp after login callbacks run, so a new
character still receives its first equipment exactly once. A rejected callback
removes the player; `Game.createBotPlayer` must return nil in that case. A rejected
first login has no session start, and must not add time since the Unix epoch to
`players.onlinetime`. Future timestamps contribute zero elapsed seconds.

Regression validation uses Oakhaven's `tools/ai_login_native.lua` only on a
disposable copy of the household database, with automatic AI presence disabled.
It checks rejected login results and saves, the three legacy characters after
timestamp recovery, all four new vocation kits, repeated login/save cycles,
and unchanged levels, experience and inventory. `tools/test_ai_presence.lua`
checks the five-minute retry delay and last-human logout grace in Lua.

Existing affected characters need one saved-data recovery: after a database
backup and while they are offline, set `lastlogin` to the recovery timestamp
only for the known equipped AI characters whose value is still zero. Do not
set timestamps for fresh samples or every zero-login player: they still need
their first-login kit. Preserve character progress, items and historical
online-time values; the backup retains the original state.
