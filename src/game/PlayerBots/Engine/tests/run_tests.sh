#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
OUT="$(mktemp /tmp/partybot-engine-tests.XXXXXX)"
OUT_SOURCE_SET="$(mktemp /tmp/partybot-source-set-tests.XXXXXX)"
OUT_SPELL_RATE="$(mktemp /tmp/partybot-spell-rate-tests.XXXXXX)"
OUT_RAID_REDUCER="$(mktemp /tmp/partybot-raid-reducer-tests.XXXXXX)"
trap 'rm -f "$OUT" "$OUT_SOURCE_SET" "$OUT_SPELL_RATE" "$OUT_RAID_REDUCER"' EXIT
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

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/ObservedSpellDamageRateTests.cpp" \
    -o "$OUT_SPELL_RATE"
"$OUT_SPELL_RATE"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidObservationReducerTests.cpp" \
    -o "$OUT_RAID_REDUCER"
"$OUT_RAID_REDUCER"

OUT_RAID_AUTHORITY="$(mktemp /tmp/partybot-raid-authority-tests.XXXXXX)"
trap 'rm -f "$OUT" "$OUT_SOURCE_SET" "$OUT_SPELL_RATE" "$OUT_RAID_REDUCER" "$OUT_RAID_AUTHORITY"' EXIT
c++ -std=c++14 -Wall -Wextra -pedantic -pthread -I "$ROOT/src/game/PlayerBots/Engine" "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentAuthorityTests.cpp" -o "$OUT_RAID_AUTHORITY"
"$OUT_RAID_AUTHORITY"
