#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
OUT="$(mktemp /tmp/partybot-engine-tests.XXXXXX)"
OUT_SOURCE_SET="$(mktemp /tmp/partybot-source-set-tests.XXXXXX)"
trap 'rm -f "$OUT" "$OUT_SOURCE_SET"' EXIT
c++ -std=c++14 -Wall -Wextra -pedantic -pthread \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/ShadowStrategies.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" \
    -o "$OUT"
"$OUT"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/ObservedDamageSourceSetTests.cpp" \
    -o "$OUT_SOURCE_SET"
"$OUT_SOURCE_SET"
