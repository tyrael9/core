#!/usr/bin/env bash
set -euo pipefail

# Optional GitHub Actions runtime harness for the Core-backed PartyBot simulator.
# The Google Drive fixture is the complete extracted-data directory:
# 5875/dbc, maps, vmaps and mmaps. World/character/login/log schemas are seeded
# from the public vmangos-deploy database image and cloned into disposable DBs.

LOG_FILE="${GITHUB_WORKSPACE:-$PWD}/simulator.log"
DB_CONTAINER="partybot-simulator-db"
DATA_DIR="${GITHUB_WORKSPACE:-$PWD}/simulator-data"
CONFIG_FILE="${GITHUB_WORKSPACE:-$PWD}/simulator-mangosd.conf"

: >"$LOG_FILE"

PLAYER_AI_HEADER="${GITHUB_WORKSPACE:-$PWD}/src/game/AI/PlayerAI.h"
PLAYER_ADMISSION_HEADER="${GITHUB_WORKSPACE:-$PWD}/src/game/AI/PlayerSpellCastAdmission.h"
SPELL_SOURCE="${GITHUB_WORKSPACE:-$PWD}/src/game/Spells/Spell.cpp"
SPELL_HEADER="${GITHUB_WORKSPACE:-$PWD}/src/game/Spells/Spell.h"
CORE_SIMULATOR_SOURCE="${GITHUB_WORKSPACE:-$PWD}/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
RETIRED_ADMISSION_PATTERN='PlayerSpellCastAdmission|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission|PartyBotSpellAdmission'
if [[ -e "$PLAYER_ADMISSION_HEADER" ]] ||
   grep -nE "$RETIRED_ADMISSION_PATTERN" "$PLAYER_AI_HEADER" "$SPELL_SOURCE" "$SPELL_HEADER" "$CORE_SIMULATOR_SOURCE"; then
    echo "[PartyBotSimulator] Retired Core spell-admission/deferred-transaction API or state returned." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: no Core spell-admission interface or deferred Spell transaction remains." | tee -a "$LOG_FILE"

# F54o must keep recipient policy in the owning-Map Bot preflight and issue an
# ordinary Player cast; no Core admission capability exists to intercept it.
F54O_FIXTURE="$(sed -n '/^    \/\/ F54o:/,/^\/\/ F57a:/p' "$CORE_SIMULATOR_SOURCE")"
if [[ -z "$F54O_FIXTURE" ]] ||
   grep -Eq 'dynamic_cast<.*Admission|std::is_base_of<.*Admission|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' <<<"$F54O_FIXTURE"; then
    echo "[PartyBotSimulator] F54o regressed from ordinary Core lifecycle." | tee -a "$LOG_FILE"
    exit 1
fi
for required in "CanCastDirectHeal" "CastSpell(healer, f54nDesperatePrayer, false)" "SimulatorSpellLifecycleProbeAI"; do
    if ! grep -Fq "$required" <<<"$F54O_FIXTURE"; then
        echo "[PartyBotSimulator] F54o ordinary-Core/preflight source assertion missing $required." | tee -a "$LOG_FILE"
        exit 1
    fi
done
echo "[PartyBotSimulator] PASS: F54o owns recipient rejection in the Bot preflight and uses ordinary Core Player::CastSpell." | tee -a "$LOG_FILE"


if [[ -z "${PARTYBOT_SIMULATOR_DATA_URL:-}" && -z "${PARTYBOT_SIMULATOR_DATA_SHA256:-}" ]]; then
    echo "[PartyBotSimulator] Runtime test skipped: configure repository secrets PARTYBOT_SIMULATOR_DATA_URL and PARTYBOT_SIMULATOR_DATA_SHA256." | tee -a "$LOG_FILE"
    exit 0
fi
if [[ -z "${PARTYBOT_SIMULATOR_DATA_URL:-}" || -z "${PARTYBOT_SIMULATOR_DATA_SHA256:-}" ]]; then
    echo "[PartyBotSimulator] Both extracted-data fixture secrets must be configured together." | tee -a "$LOG_FILE"
    exit 1
fi
if [[ "$PARTYBOT_SIMULATOR_DATA_URL" != https://* ]]; then
    echo "[PartyBotSimulator] The extracted-data fixture URL must use HTTPS." | tee -a "$LOG_FILE"
    exit 1
fi

cleanup() {
    if docker container inspect "$DB_CONTAINER" >/dev/null 2>&1; then
        docker logs "$DB_CONTAINER" >>"$LOG_FILE" 2>&1 || true
        docker rm -f "$DB_CONTAINER" >/dev/null 2>&1 || true
    fi
}
trap cleanup EXIT

command -v docker >/dev/null
command -v python3 >/dev/null

DATA_ARCHIVE="$PWD/partybot-simulator-extracted-data.tar.gz"
if [[ "$PARTYBOT_SIMULATOR_DATA_URL" == *"drive.google.com"* || "$PARTYBOT_SIMULATOR_DATA_URL" == *"docs.google.com"* ]]; then
    echo "[PartyBotSimulator] Downloading the 5875 extracted-data fixture from Google Drive." | tee -a "$LOG_FILE"
    GDOWN_VENV="$PWD/.partybot-gdown-venv"
    python3 -m venv "$GDOWN_VENV"
    "$GDOWN_VENV/bin/python" -m pip install --disable-pip-version-check --quiet "gdown==6.5.1"
    "$GDOWN_VENV/bin/gdown" --continue --retries 3 --timeout 60 "$PARTYBOT_SIMULATOR_DATA_URL" --output "$DATA_ARCHIVE"
else
    # Supports HTTPS object URLs such as an OCI Object Storage pre-authenticated
    # request (PAR). Keep the bucket private; the URL itself grants read-only
    # access to this single immutable archive. Never print the signed URL.
    echo "[PartyBotSimulator] Downloading the 5875 extracted-data fixture from a direct HTTPS source." | tee -a "$LOG_FILE"
    command -v curl >/dev/null
    curl --fail --location --show-error \
        --retry 5 --retry-all-errors --retry-delay 5 \
        --connect-timeout 30 --max-time 1800 \
        "$PARTYBOT_SIMULATOR_DATA_URL" --output "$DATA_ARCHIVE"
fi
printf '%s  %s\n' "$(printf '%s' "$PARTYBOT_SIMULATOR_DATA_SHA256" | tr '[:upper:]' '[:lower:]')" "$DATA_ARCHIVE" | sha256sum --check

rm -rf "$DATA_DIR"
mkdir -p "$DATA_DIR" "$PWD/simulator-logs"
tar -xzf "$DATA_ARCHIVE" -C "$DATA_DIR"

DBC_DIR="$DATA_DIR/5875/dbc"
for required in Map.dbc FactionTemplate.dbc CreatureDisplayInfo.dbc; do
    if [[ ! -s "$DBC_DIR/$required" ]]; then
        echo "[PartyBotSimulator] Missing required DBC file: 5875/dbc/$required" | tee -a "$LOG_FILE"
        exit 1
    fi
done

for required_dir in maps vmaps mmaps; do
    if [[ ! -d "$DATA_DIR/$required_dir" ]] || ! find "$DATA_DIR/$required_dir" -type f -print -quit | grep -q .; then
        echo "[PartyBotSimulator] Missing or empty extracted-data directory: $required_dir/" | tee -a "$LOG_FILE"
        exit 1
    fi
done

echo "[PartyBotSimulator] Starting isolated MariaDB fixture." | tee -a "$LOG_FILE"
docker rm -f "$DB_CONTAINER" >/dev/null 2>&1 || true
docker run --detach \
    --name "$DB_CONTAINER" \
    --publish 127.0.0.1:3306:3306 \
    --env MARIADB_ROOT_PASSWORD=password \
    --env MARIADB_USER=mangos \
    --env MARIADB_PASSWORD=mangos \
    --env VMANGOS_DEPLOY_VERSION=1 \
    --env VMANGOS_REALMLIST_NAME=PartyBotSimulator \
    --env VMANGOS_REALMLIST_ADDRESS=127.0.0.1 \
    --env VMANGOS_REALMLIST_PORT=8085 \
    --env VMANGOS_REALMLIST_ICON=1 \
    --env VMANGOS_REALMLIST_TIMEZONE=0 \
    --env VMANGOS_REALMLIST_ALLOWED_SECURITY_LEVEL=0 \
    --env VMANGOS_ENABLE_AUTOMATIC_WORLD_DB_CORRECTIONS=0 \
    --env VMANGOS_HALT_ON_MIGRATION_EDITS=0 \
    --env VMANGOS_PROCESS_CUSTOM_SQL=0 \
    ghcr.io/mserajnik/vmangos-database:latest >/dev/null

database_ready=0
for attempt in $(seq 1 180); do
    # The image entrypoint first starts a temporary socket-only MariaDB while
    # importing seed SQL. Require the final TCP listener used by mangosd.
    if docker exec "$DB_CONTAINER" mariadb-admin \
        --host=127.0.0.1 --protocol=tcp \
        --user=root --password=password ping --silent >/dev/null 2>&1; then
        database_ready=1
        break
    fi
    sleep 2
done

if [[ "$database_ready" != "1" ]]; then
    echo "[PartyBotSimulator] MariaDB did not become ready within six minutes." | tee -a "$LOG_FILE"
    docker logs "$DB_CONTAINER" >>"$LOG_FILE" 2>&1 || true
    exit 1
fi

# Clone every Core schema. The simulator guard will only accept these copies.
for source_schema in mangos characters realmd logs; do
    target_schema="partybot_sim_$source_schema"
    docker exec "$DB_CONTAINER" mariadb --user=root --password=password --execute \
        "CREATE DATABASE $target_schema DEFAULT CHARSET utf8 COLLATE utf8_general_ci; GRANT ALL ON $target_schema.* TO 'mangos'@'%'; FLUSH PRIVILEGES;"
    docker exec "$DB_CONTAINER" bash -o pipefail -c \
        "mariadb-dump --user=root --password=password --single-transaction --skip-lock-tables '$source_schema' | mariadb --user=root --password=password '$target_schema'"
done

CONFIG_TEMPLATE="$PWD/build/src/mangosd/mangosd.conf.dist"
MANGOSD_BIN="$PWD/build/src/mangosd/mangosd-simulator"
if [[ ! -s "$CONFIG_TEMPLATE" || ! -x "$MANGOSD_BIN" ]]; then
    echo "[PartyBotSimulator] Expected configured mangosd-simulator binary/config were not found under build/src/mangosd." | tee -a "$LOG_FILE"
    exit 1
fi

python3 - "$CONFIG_TEMPLATE" "$CONFIG_FILE" "$DATA_DIR" "$PWD/simulator-logs" <<'PY'
import re
import sys

template, destination, data_dir, logs_dir = sys.argv[1:]
with open(template, "r", encoding="utf-8") as source:
    config = source.read()

replacements = {
    "DataDir": f'"{data_dir}"',
    "LogsDir": f'"{logs_dir}"',
    "LoginDatabase.Info": '"127.0.0.1;3306;mangos;mangos;partybot_sim_realmd"',
    "WorldDatabase.Info": '"127.0.0.1;3306;mangos;mangos;partybot_sim_mangos"',
    "CharacterDatabase.Info": '"127.0.0.1;3306;mangos;mangos;partybot_sim_characters"',
    "LogsDatabase.Info": '"127.0.0.1;3306;mangos;mangos;partybot_sim_logs"',
    "PartyBot.Simulator.Enable": "1",
    "PartyBot.Simulator.DatabaseNamePrefix": "partybot_sim_",
    "PartyBot.Simulator.MapId": "33",
    "PlayerBot.DecisionTrace": "1",
    "PlayerBot.EngineEnabled": "1",
}

for key, value in replacements.items():
    pattern = re.compile(r"^\s*" + re.escape(key) + r"\s*=.*$", re.MULTILINE)
    config, count = pattern.subn(f"{key} = {value}", config)
    if count != 1:
        raise SystemExit(f"Expected exactly one config entry for {key}, found {count}")

with open(destination, "w", encoding="utf-8") as output:
    output.write(config)
PY

echo "[PartyBotSimulator] Running one-shot Stages A-F27 Core simulator on disposable schemas." | tee -a "$LOG_FILE"
set +e
# Run under GDB so a post-scenario shutdown crash produces a useful native
# backtrace in the uploaded artifact. --return-child-result preserves the
# inferior's exit status; a signal is still a hard CI failure.
timeout --signal=TERM --kill-after=15s 10m gdb --batch --return-child-result \
    -ex "set pagination off" \
    -ex "set print thread-events off" \
    -ex "handle SIGPIPE nostop noprint pass" \
    -ex run \
    -ex 'printf "[PartyBotSimulator] GDB inferior exit code: %d\\n", $_exitcode' \
    -ex "thread apply all bt full" \
    --args "$MANGOSD_BIN" -c "$CONFIG_FILE" 2>&1 | tee -a "$LOG_FILE"
simulator_status=${PIPESTATUS[0]}
set -e
echo "[PartyBotSimulator] GDB/timeout wrapper exit status: $simulator_status" | tee -a "$LOG_FILE"

if [[ "$simulator_status" != "0" ]]; then
    echo "[PartyBotSimulator] mangosd exited with status $simulator_status." | tee -a "$LOG_FILE"
    exit "$simulator_status"
fi

clear_idle_host_line="$(grep -F '[PartyBotSimulator] ClearIdleTarget host fixture:' "$LOG_FILE" | tail -n 1)"
for expected in \
    "staleTargetMissing=1" "validClear=1" \
    "wrongActor=1" "wrongActorNoSideEffect=1" \
    "wrongMap=1" "wrongMapNoSideEffect=1" \
    "wrongInstance=1" "wrongInstanceNoSideEffect=1" \
    "wrongBotMap=1" "wrongBotMapNoSideEffect=1" \
    "wrongBotInstance=1" "wrongBotInstanceNoSideEffect=1" \
    "selectionDrift=1" "selectionDriftNoSideEffect=1" \
    "combatVeto=1" "combatNoSideEffect=1" \
    "castVeto=1" "castNoSideEffect=1" "cleanup=1"; do
    if [[ "$clear_idle_host_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] ClearIdleTarget real-host fixture assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: ClearIdleTarget used the real PartyBotAI owning-Map host to clear a missing idle selection, and rejected wrong actor/snapshot Map/Instance/Bot-member Map/Instance, live selection drift, combat and an active Core Spell without side effects." "$LOG_FILE"; then
    echo "[PartyBotSimulator] ClearIdleTarget real-host PASS marker missing." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: ClearIdleTarget real-host identity/race/combat/cast rejection and no-side-effect gates." | tee -a "$LOG_FILE"

if ! grep -Fq "[PartyBotSimulator] PASS: real Creature updates, a Core-calculated applied-damage threat component matched the real ThreatManager increment, and Core retained its 110% melee target switching." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core applied-damage threat-impact parity assertion marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: negative flat spell-threat estimator rejected incomplete target sets, invalid masks, duplicate/unresolved targets and mixed-sign spells without emitting impacts." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Missing negative flat spell-threat fail-closed PASS marker." >&2
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: a real harmful Core aura spell routed negative flat spell_threat to its affected hostile and matched the estimator against the actual ThreatManager delta." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The negative flat spell-threat Core cast parity assertion marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: a real Core Aura update delivered one periodic damage tick through Aura::PeriodicTick and Unit::DealDamage(DOT); the applied-tick threat component matched the actual ThreatManager delta." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core periodic-damage tick threat parity marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: a real Core periodic-healing Aura tick distributed half the effective healing across both live hostile references; the component matched each actual ThreatManager delta." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core periodic-healing assist tick threat parity marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: Core PERIODIC_ENERGIZE granted assist threat for energy but not mana, while OBS_MOD_MANA did grant mana assist threat; the component matched each real two-hostile ThreatManager result." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core periodic-power assist threat parity marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: a real Core periodic mana-leech tick drained target Mana, credited the caster's effective Mana gain and matched the target ThreatManager delta with the direct 50-percent assist component." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core periodic mana-leech threat parity marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: a real Core periodic life-leech tick matched both the hostile damage threat and the self-heal assist fan-out across two hostile ThreatManagers." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core periodic life-leech composite threat parity marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "impactMatches=1" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core applied-damage threat-impact estimate did not match the actual ThreatManager increment." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] Actor cleanup: boss=1 tank=1 damageDealer=1." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The actor cleanup PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi


if ! grep -Fq "[PartyBotSimulator] PASS: PartyBotEngine selected a tank-assist action and executed real Unit::Attack against a hostile Core Creature." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The PartyBotEngine attack-executor PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: PartyBotEngine selected healer triage and the Core Spell pipeline applied a real Lesser Heal effect." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The PartyBotEngine Core spell/heal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi


if ! grep -Fq "[PartyBotSimulator] PASS: Engine action ID flowed through PartyBotAI into Core Spell::prepare/finish; one action_id correlated the adapter attempt/result and the later successful Core cast terminal, with real healing and mana effects." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The PartyBotAI-to-Core-Spell action correlation PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F20 DecisionSummary aggregated the complete executed Core Player heal report and emitted the bounded encounter summary." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F20 DecisionSummary Core fixture PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F24 candidate detail cap reported five complete candidates, retained the selected Core heal first after execution, emitted three rows and counted two omitted alternatives." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F24 bounded candidate detail Core fixture PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f24_summary_line="$(grep -E '\[PartyBotEngineTrace\].*event=decision_summary .*group=[0-9]+ map=33 instance=[0-9]+ .*candidates=5 selected=1 executed=1 execution_failed=0 channel_losers=0 missing_action=4 impossible=0 useless=0 multiplier_veto=0 invalid_priority=0 threat_unknown=0 threat_budget_veto=0 pending_queued=0 candidate_detail_limit=3 candidate_detail_omitted=2([^[:alnum:]_]|$)' "$LOG_FILE" | head -n 1)"
f24_group_id="$(printf '%s\n' "$f24_summary_line" | grep -Eo 'group=[0-9]+' | cut -d= -f2)"
f24_encounter_id="$(printf '%s\n' "$f24_summary_line" | grep -Eo 'encounter_id=[0-9]+' | cut -d= -f2)"
f24_instance_id="$(printf '%s\n' "$f24_summary_line" | grep -Eo 'instance=[0-9]+' | cut -d= -f2)"
f24_bot_guid="$(printf '%s\n' "$f24_summary_line" | grep -Eo 'bot=[0-9]+' | cut -d= -f2)"
if [[ -z "$f24_group_id" || -z "$f24_encounter_id" || ! "$f24_instance_id" =~ ^[1-9][0-9]*$ || -z "$f24_bot_guid" ]]; then
    echo "[PartyBotSimulator] Could not identify the unique F24 Core Player encounter/instance/bot from its decision summary." | tee -a "$LOG_FILE"
    exit 1
fi

# Other simulator scenarios may legitimately reuse group/map/instance IDs. Scope
# F24 candidate rows to the exact encounter and Player that emitted its summary.
candidate_detail_rows="$(grep -Ec "\\[PartyBotEngineTrace\\].*encounter_id=$f24_encounter_id .*event=candidate .*group=$f24_group_id map=33 instance=$f24_instance_id bot=$f24_bot_guid([[:space:]]|$)" "$LOG_FILE" || true)"
if [[ "$candidate_detail_rows" != "3" ]]; then
    echo "[PartyBotSimulator] Expected exactly three F24 Core Player candidate detail rows for encounter_id=$f24_encounter_id bot=$f24_bot_guid, found $candidate_detail_rows." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Eq "\\[PartyBotEngineTrace\\].*encounter_id=$f24_encounter_id .*event=candidate .*group=$f24_group_id map=33 instance=$f24_instance_id bot=$f24_bot_guid .*action=core_player_heal .*status=executed" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The selected Core heal was not retained in the F24 candidate detail sample after execution." | tee -a "$LOG_FILE"
    exit 1
fi
decision_summary_count="$(grep -Ec '\[PartyBotEngineTrace\].*event=decision_summary .*candidates=5 selected=1 executed=1 execution_failed=0 channel_losers=0 missing_action=4 impossible=0 useless=0 multiplier_veto=0 invalid_priority=0 threat_unknown=0 threat_budget_veto=0 pending_queued=0 candidate_detail_limit=3 candidate_detail_omitted=2([^[:alnum:]_]|$)' "$LOG_FILE" || true)"
if [[ "$decision_summary_count" != "1" ]]; then
    echo "[PartyBotSimulator] Expected exactly one complete F20 decision_summary for the executed Core Player heal, found $decision_summary_count." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F29 real PartyBotAI::UpdateAI registered the production out-of-combat follow policy but emitted no candidate while the bot was in combat, with no Legacy policy entry or Shadow-policy registration." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F29 NewEngine combat-veto/no-Legacy-fallback PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F21 copied real Core shapeshift form, pending spell ID/state/target and member position, plus hostile creature entry/rank/world-boss identity into the bounded party heartbeat." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F21 Core snapshot/heartbeat PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f21_heartbeat_count="$(grep -E '\[PartyBotEngineTrace\].*event=party_snapshot .*facts=.*form=1,' "$LOG_FILE" | grep -Ec 'cast=2050:[0-9]+:[0-9]+:[0-9]+,pos=-?[0-9]+/-?[0-9]+/-?[0-9]+.*entry=[0-9]+,rank=[0-9]+,boss=[01]' || true)"
if [[ "$f21_heartbeat_count" != "1" ]]; then
    echo "[PartyBotSimulator] Expected exactly one F21 heartbeat containing the real form/cast/position and hostile identity fields, found $f21_heartbeat_count." | tee -a "$LOG_FILE"
    exit 1
fi
f22_damage_count="$(grep -Ec '\[PartyBotEngineTrace\].*event=damage_taken .*attacker=[1-9][0-9]* damage=[1-9][0-9]* health_before=[1-9][0-9]* health_after=0 spell=0 damage_type=[0-9]+' "$LOG_FILE" || true)"
if [[ "$f22_damage_count" != "1" ]]; then
    echo "[PartyBotSimulator] Expected exactly one real lethal Player damage_taken event, found $f22_damage_count." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F22 recorded the real Core Unit::DealDamage health delta through PlayerAI/PartyBotAI with attacker, spell and damage-type attribution." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: with the ordinary grouped Player's AI pointer cleared, real Core Unit::DealDamage recorded its exact post-mitigation HP delta and attacker/spell/type attribution in the shared PartyCoordinator, independently of PlayerAI; the same member also produced one sampled health, death and resurrection trace" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F58b did not capture a real grouped human Player damage event while PlayerAI was null." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F58b real grouped human damage capture without PlayerAI." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: F58c live current hostile-source closure and fail-closed negatives." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F58c did not validate live current hostile-source closure against Core damage observations." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F58c live current hostile-source closure and fail-closed negatives." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: F58d built a conservative two-window melee pressure rate from live Core CleanDamage physical/absorb/resist components, calculated the health-depletion lower bound, and rejected DoT or incomplete mitigation evidence." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F58d did not validate the two-window melee pressure-rate and TTD lower-bound fixture." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F58d two-window melee pressure rate and health-depletion lower bound." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: F58i used real Core damage observations across an actual hostile target switch; after the hostile returned to the assessed member, source closure and melee pressure both rejected the mixed-target window." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F58i did not validate encounter-wide damage history and target-transition invalidation against real Core damage." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F58i real Core hostile target-switch invalidation." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: F58j observed real melee and Shadow Bolt damage from the same current hostile in one encounter window; source closure stayed complete while the melee-rate estimator rejected the mixed mechanism." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F58j did not validate same-source mixed damage-mechanism rejection against real Core damage." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F58j same-source mixed damage-mechanism rejection." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: F58m removed a live hostile with retained Core damage samples, verified a same-template replacement under a new GUID, and rejected both stale source history and the unsampled newcomer." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F58m did not validate live Core hostile despawn/replacement and newcomer-without-history rejection." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F58m Core hostile source-set transition and fail-closed history rejection." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: F58n built a two-window direct-spell pressure diagnostic from eight real Core Shadow Bolt impacts across two current hostiles, with spell-specific mitigation evidence and no melee/periodic samples." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F58n did not validate two-window direct-spell pressure against natural Core damage events." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F58n natural direct-spell two-window pressure estimate." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: F66a inventoried a bounded single-hostile Vanilla 5875 direct-damage SpellEntry with a matching player class-skill eligibility row; Swipe chain profiles were rejected and no PartyBot action was executed, while spellbook learnability, proc closure, damage bound, impact admission and production registration remain unproven." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F66a found no bounded loaded Vanilla 5875 direct-damage profile with a matching player class-skill eligibility row and all Swipe negative gates." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F66a loaded Vanilla direct-damage profile and player class-skill eligibility audit (profile discovery only; not action acceptance)." | tee -a "$LOG_FILE"
if ! grep -Eq "\\[PartyBotSimulator\\] F66b profile candidate\\[[0-9]+\\]: .*firstMappedSkillId=[0-9]+ .*firstMappedSkillCategory=[0-9]+ .*petSkillAbilityRows=[0-9]+ .*nonTrainableRows=[0-9]+ .*triggerLearnSpellParents=[0-9]+ .*learnedBySpellRows=[0-9]+ .*talentCost=[0-9]+ .*starterSpellMatches=[0-9]+ .*questRewardSpellMatches=[0-9]+ .*questRewardCastMatches=[0-9]+ .*acquisitionSources=[0-9]+ .*spellValid=[01] .*projectileSpeed=[0-9.]+ reflectable=[01] " "$LOG_FILE"; then
    echo "[PartyBotSimulator] F66b did not emit expanded acquisition-route, skill-line and projectile/reflect fields for every profile candidate." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Eq "\\[PartyBotSimulator\\] F66b candidate acquisition-route audit: staticCandidates=[1-9][0-9]* classSkillCandidates=[0-9]+ candidatesWithAcquisitionRoute=[0-9]+" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F66b did not emit its complete candidate acquisition-route summary." | tee -a "$LOG_FILE"
    exit 1
fi
static_candidate_count="$(grep -Ec "\\[PartyBotSimulator\\] F66b profile candidate\\[[0-9]+\\]:" "$LOG_FILE")"
expected_static_candidate_count="$(grep -oE 'staticCandidates=[0-9]+' "$LOG_FILE" | tail -n 1 | cut -d= -f2)"
if [[ -z "$expected_static_candidate_count" || "$static_candidate_count" -ne "$expected_static_candidate_count" ]]; then
    echo "[PartyBotSimulator] F66b per-candidate diagnostic count does not match the bounded static inventory." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F66b classified the complete bounded direct-damage profile inventory against acquisition routes and impact constraints (discovery only; no castability or action acceptance implied)." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: F66c a real Human Priest learned Smite rank 1, passed Player class/race and SpellMgr validation, and completed a non-triggered Core cast with hostile damage and ThreatManager credit against a pinned level-1 hostile." "$LOG_FILE" ||
   ! grep -Eq "\\[PartyBotSimulator\\] F66c real Priest spell proof: .*hostileLevelPinned=1 hostileLevel=1 .*damageApplied=1 .*threatApplied=1 " "$LOG_FILE"; then
    echo "[PartyBotSimulator] F66c did not prove a real Human Priest spellbook entry and completed Core Smite damage/threat." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F66c real Player spellbook, cast completion, damage and threat are required." | tee -a "$LOG_FILE"
# CoreCombatSimulator records minimum observed HP separately from final HP.
# Reflected damage can be followed by a health rebound; assert the minimum.
if ! grep -Eq "\\[PartyBotSimulator\\] F66d reflected Smite impact: profileReflectable=1 staticReflectable=1 targetPassive=1 auraAttached=1 auraActive=1 targetInfo=1 miss=11 reflectResult=0 reflectionOutcome=1 castResult=[0-9]+ prepared=1 completed=1 casterHealth=[0-9]+>min:[0-9]+>final:[0-9]+ casterDamaged=1 originalTargetHealth=[0-9]+>[0-9]+ originalTargetUntouched=1 auraRemoved=1 spellRowRestored=1 cleanup=1\\." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F66d did not prove Core SPELL_MISS_REFLECT, successful reflected resolution, passive-target isolation and caster damage." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F66d Core TargetInfo recorded SPELL_MISS_REFLECT with a successful reflected result, the isolated passive hostile took no damage, the caster took reflected Smite damage, and temporary Aura/SpellEntry state was restored." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F66d did not prove reflected Smite impact and complete temporary-state cleanup." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F66d reflected Smite impact and temporary-state cleanup are required." | tee -a "$LOG_FILE"
# `targetProcessed` remains diagnostic here: a cast can apply and retire within one Map::Update,
# so the observer may only sample the pre-impact TargetInfo. The gate requires miss=0, real HP loss,
# exact ThreatManager parity, SpellEntry restoration, and cleanup instead.
if ! grep -Eq "\\[PartyBotSimulator\\] F66e Smite direct threat parity: profile=1 hostileCreated=1 playerCreated=1 procMetadataClosed=1 playerNoAuras=1 hostileNoAuras=1 actorsHaveNoAuras=1 spellbookKnown=1 classRaceEligible=1 playerSpellValid=1 directEffect=1 targetInfo=1 targetProcessed=[01] miss=0 crit=[01] castResult=[0-9]+ prepared=1 completed=1 health=[0-9]+>[0-9]+ appliedDamage=[1-9][0-9]* threat=[0-9.]+>[0-9.]+ actualDelta=[0-9.]+ multiplier=[0-9.]+ flatSpellThreat=[0-9]+ flatThreatEligible=[01] expectedDirect=[0-9.]+ expectedFlat=[0-9.]+ expectedTotal=[0-9.]+ threatParity=1 alwaysHit=1 spellRowRestored=1 spellPower=0 holyResistance=0 cleanup=1\\." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F66e did not emit a landed, non-reflected Smite impact with exact Core threat parity and full cleanup." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F66e a real non-reflected Smite impact captured Core hit/crit outcome and exactly reconciled ThreatManager delta as applied-damage threat plus separately calculated eligible flat SpellThreatEntry threat, with clean actor teardown." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F66e did not prove real Smite damage/crit capture and separate direct/flat threat parity." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F66e Core non-reflected Smite damage, hit/crit and separate direct/flat threat parity are required." | tee -a "$LOG_FILE"
if ! grep -Eq "\\[PartyBotSimulator\\] F66h Smite pre-cast damage/threat upper bound: profile=1 maxEffect=[0-9.]+ upperBoundValid=1 estimateComplete=1 impactRows=[1-2] maxAppliedDamage=[1-9][0-9]* actualDamage=[1-9][0-9]* damageWithin=1 estimatedThreat=[0-9.]+ actualThreat=[0-9.]+ threatWithin=1 cleanup=1\\." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F66h did not prove a deterministic max-effect and complete direct-damage threat upper bound around real Smite." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F66h proved a deterministic Core maximum-effect calculation and complete single-hostile Smite threat upper bound containing the real damage and ThreatManager delta, without consuming shared simulator RNG." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F66h did not emit its exact Core damage/threat upper-bound PASS marker." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F66h Core-derived direct damage and threat upper bounds are required." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: F58o observed a natural per-source Shadow Bolt rank change across the two age windows, rejected it as UnsupportedDamageMechanic, and cleared every partial pressure/TTD output." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F58o did not validate real Core direct-spell identity-change rejection." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F58o natural spell-rank identity change rejected with no partial estimate." | tee -a "$LOG_FILE"
if ! grep -Fq "[PartyBotSimulator] PASS: F58p retained eight natural direct Shadow Bolt impacts across two current hostiles and added one natural Shadow Word: Pain tick; the direct-spell policy rejected the mixed history as UnsupportedDamageMechanic and cleared all partial pressure/TTD output." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F58p did not validate real Core direct/periodic damage isolation." | tee -a "$LOG_FILE"
    exit 1
fi
echo "[PartyBotSimulator] PASS: F58p natural direct/periodic spell mixture rejected with no partial estimate." | tee -a "$LOG_FILE"
engine_action_attempt_count="$(grep -Ec '\[PartyBotEngineTrace\].*event=engine_action_attempt .*action=core_player_heal([[:space:]]|$)' "$LOG_FILE" || true)"
engine_action_result_count="$(grep -Ec '\[PartyBotEngineTrace\].*event=engine_action_result .*action=core_player_heal .*attempted=1 result=success reason=adapter_returned_success([^[:alnum:]_]|$)' "$LOG_FILE" || true)"
if [[ "$engine_action_attempt_count" != "2" || "$engine_action_result_count" != "2" ]]; then
    echo "[PartyBotSimulator] Expected exactly two Core Player heal adapter attempt/result pairs (F34 + F35), found attempts=$engine_action_attempt_count results=$engine_action_result_count." | tee -a "$LOG_FILE"
    exit 1
fi
engine_action_attempt_line="$(grep -E '\[PartyBotEngineTrace\].*event=engine_action_attempt .*action=core_player_heal([[:space:]]|$)' "$LOG_FILE" | head -n 1)"
engine_action_result_line="$(grep -E '\[PartyBotEngineTrace\].*event=engine_action_result .*action=core_player_heal .*attempted=1 result=success reason=adapter_returned_success([^[:alnum:]_]|$)' "$LOG_FILE" | head -n 1)"
engine_action_attempt_id="$(printf '%s\n' "$engine_action_attempt_line" | grep -Eo 'action_id=[0-9]+' | cut -d= -f2)"
engine_action_result_id="$(printf '%s\n' "$engine_action_result_line" | grep -Eo 'action_id=[0-9]+' | cut -d= -f2)"
engine_action_attempt_encounter="$(printf '%s\n' "$engine_action_attempt_line" | grep -Eo 'encounter_id=[0-9]+' | cut -d= -f2)"
engine_action_result_encounter="$(printf '%s\n' "$engine_action_result_line" | grep -Eo 'encounter_id=[0-9]+' | cut -d= -f2)"
engine_action_attempt_seq="$(printf '%s\n' "$engine_action_attempt_line" | grep -Eo 'seq=[0-9]+' | cut -d= -f2)"
engine_action_result_seq="$(printf '%s\n' "$engine_action_result_line" | grep -Eo 'seq=[0-9]+' | cut -d= -f2)"
if [[ -z "$engine_action_attempt_id" || "$engine_action_attempt_id" != "$engine_action_result_id" ||
      -z "$engine_action_attempt_encounter" ||
      "$engine_action_attempt_encounter" != "$engine_action_result_encounter" ||
      -z "$engine_action_attempt_seq" || -z "$engine_action_result_seq" ||
      "$engine_action_result_seq" -le "$engine_action_attempt_seq" ]]; then
    echo "[PartyBotSimulator] Core Player heal action trace did not preserve one action_id/encounter_id and ordered attempt/result sequences." | tee -a "$LOG_FILE"
    exit 1
fi
engine_cast_terminal_count="$(grep -Ec "\\[PartyBotEngineTrace\\].*encounter_id=$engine_action_attempt_encounter .*event=cast_terminal .*action_id=$engine_action_attempt_id .*spell=2050 .*success=1 interrupted=0 outcome=completed([^[:alnum:]_]|$)" "$LOG_FILE" || true)"
if [[ "$engine_cast_terminal_count" != "1" ]]; then
    echo "[PartyBotSimulator] Expected exactly one successful Core cast_terminal for Engine action_id=$engine_action_attempt_id, found $engine_cast_terminal_count." | tee -a "$LOG_FILE"
    exit 1
fi
engine_cast_terminal_line="$(grep -E "\\[PartyBotEngineTrace\\].*encounter_id=$engine_action_attempt_encounter .*event=cast_terminal .*action_id=$engine_action_attempt_id .*spell=2050 .*success=1 interrupted=0 outcome=completed([^[:alnum:]_]|$)" "$LOG_FILE" | tail -n 1)"
engine_cast_terminal_seq="$(printf '%s\n' "$engine_cast_terminal_line" | grep -Eo 'seq=[0-9]+' | cut -d= -f2)"
if [[ -z "$engine_cast_terminal_seq" || "$engine_cast_terminal_seq" -le "$engine_action_result_seq" ]]; then
    echo "[PartyBotSimulator] Core cast_terminal must follow the Engine action adapter result in encounter sequence order." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F32 Core Spell::finish delivered a value-only terminal event to the registered Engine listener with the same action/encounter/spell/target correlation as the adapter attempt; Core success was distinct from SPELL_CAST_OK acceptance." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F32 Core Spell terminal-listener PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F34 released the registered continuation only after the matching successful Core terminal and executed it through the next Engine pending dispatch." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F34 Core-terminal continuation PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F35 gated one follow-up on two distinct successful Core Spell::finish terminals and dispatched it through the normal Engine pending queue." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F35 multi-prerequisite Core-terminal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F35 resolved a real Core terminal alternative group, rejected the higher-priority wrong-status branch, and dispatched the valid branch." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F35 Core-terminal alternative-group PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F36 required both the synchronous successful ActionResult and the later successful Core Spell::finish for the same action ID before dispatching its child." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F36 mixed ActionResult/Core terminal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F39 emitted a correlated Reached terminal only after natural PointMovementGenerator completion and destination tolerance check; the movement prerequisite released its continuation through the next pending dispatch, while ClearType produced Interrupted." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F39 typed movement-terminal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F39b MovementExpired(true) interrupted the top stacked Engine point request, reset the previous request, and classified its non-arrival terminal as Failed rather than Reached." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F39b reset-expiry typed movement-terminal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F39c Map::Remove(false) invoked the PartyBotAI Map-leave cleanup, retired the pending PointMovement correlation, and ignored a late terminal before Session/MotionMaster destruction." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F39c Point Movement Map-leave cleanup PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F39d Core Player death finalized the active PointMovementGenerator in-world, delivered exactly one correlated Interrupted terminal, and cleared the owning PartyBotAI request before Session retirement." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F39d Point Movement death-cleanup PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: charm-style temporary Player control routed the interrupted PointMovement terminal to the retained Session-owned PartyBotAI, cleared its exact pending request, and restored that AI before Session retirement." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F39e temporary-control Point Movement PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F42 real Core aggregated single-slot use/rejection, a two-ON_USE-slot prototype with distinct real spell IDs and finite per-slot charges, and a real delayed Brimstone/Fireball ON_USE cancellation before and after its Core charge mutation." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F42 real delayed ON_USE cancellation PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F46 bounded self-utility spell audit scanned the loaded Vanilla 5875 SpellEntry table; only self-aura spells with both caster/target proc suppression and no ScriptMgr, spell-threat, spell-proc, trigger-child, periodic or area path were listed as eligible candidates." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F46 bounded self-utility spell audit PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F47 audited loaded Vanilla item prototypes and every ON_USE spell slot; only items whose complete ON_USE fan-out consists of positive bounded self-aura spells outside Core's item-proc exception families were listed as candidates." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F47 item-backed self-utility audit PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F48 used the real Vanilla Elixir of Minor Agility ON_USE item through Player::CastItemUseSpell; Core applied the self-targeted Lesser Agility aura/stat change, aggregated its successful child and CountChanged stack mutation, then rejected an immediate repeat on the item's cooldown without consuming another item or applying a second effect." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F48 real item-backed self-utility Core execution PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F49 selected an item-backed self-utility candidate through PartyBotEngine, revalidated exact inventory identity before Core item use, correlated the Engine action ID with ItemUseTerminal, applied the real Core aura/stat and stack mutation, rejected a stale removed-item race without side effects, and suppressed a cooldown-blocked repeat before dispatch." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F49 Engine-selected item-backed utility PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi


if ! grep -Fq "[PartyBotSimulator] PASS: real Core stackable item use reduced a two-potion stack to one with a CountChanged before-effects record, and using the cast item as its own reagent consumed three items once with a GUID-less ReagentConsumed before-effects record." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F45 real-Core stack-count/item-as-reagent mutation PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: CancelOwnCastAction cancelled exact Engine-owned PREPARING, DELAYED Fireball and CHANNELED Mind Flay Player spells through Core SpellCaster::InterruptSpell, rejected stale/replaced and unknown-threat dispatch, emitted matching Interrupted terminals, suppressed delayed impacts and removed the channel aura." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The CancelOwnCastAction identity-safe Core interruption PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: generic Core target maintenance cleared an idle stale selection, selected a live hostile and rejected a stale friendly target without disturbing Player combat state." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F43 generic target-maintenance accepted/rejected/cleanup marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: MoveDistanceAction accepted Core MoveDistance over live Follow and Chase, preserved and restored the underlying targeted movement on Distancing expiry, preserved combat/threat state, and rejected unrelated Point and stale-victim requests." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The MoveDistanceAction Core Distancing lifecycle PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

stop_chase_line="$(grep -F '[PartyBotSimulator] StopChaseAction:' "$LOG_FILE" | tail -n 1)"
for expected in \
    "registered=1" "selected=1" "followStackedBefore=1" "stopped=1" \
    "followDropped=1" "statePreserved=1" "staleRejected=1" \
    "pointRejected=1" "pointRestored=1" "victimRaceRejected=1" "cleanup=1"; do
    if [[ "$stop_chase_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] StopChaseAction fixture assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: StopChaseAction expired only a current-victim Core Chase, allowed Core to remove its underlying Follow, preserved victim/selection/combat/melee/spell/health/power/threat state, and rejected stale or unrelated movement before side effects." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The StopChaseAction current-victim cancellation PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F43 StopUnattackableTarget used live Core preflight to reject a stale negative snapshot, then AttackStop detached only the invalid victim while preserving combat state." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F43 unattackable-victim AttackStop PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: real five-Player Group PartySnapshotBuilder captured a live Core Polymorph Aura, DpsAssistTrigger excluded the controlled hostile, stale select and attack candidates were rejected by final live Core CC preflight without side effects, a stale MainTank-assist attack was rejected after the MainTank changed target with no DPS side effects, and fresh target handoff completed with Group/session cleanup." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F44 five-Player Group live-CC/DPS assist/target-handoff PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: RegisterInitialNewEngineStrategies registered the production TankThreatTrigger; a Tank-role off-tank selected a live hostile attacking the healer, preserved the human Main Tank primary lease, executed Core target and attack actions on fresh snapshots, then dealt real Core damage that raised ThreatManager threat above the healer and established aggro." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The production TankThreatTrigger/F59a threat-acquisition PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F59b a Tank with prior Core threat observed a real healer aggro pull, rebuilt a fresh snapshot, executed the aggro-recovery attack through the Engine, crossed Core's strict 110%/130% threat threshold, and Core switched the hostile back to the Tank." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Observed F59b PASS line (for exact-marker diagnostics):" | tee -a "$LOG_FILE"
    grep -F "[PartyBotSimulator] PASS: F59b" "$LOG_FILE" | tail -n 1 | tee -a "$LOG_FILE" || true
    echo "[PartyBotSimulator] The required F59b real Core aggro-loss/recovery PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f59b_recovery_line="$(grep -F '[PartyBotSimulator] F59b Tank aggro recovery:' "$LOG_FILE" | tail -n 1)"
for expected in "lossObserved=1" "snapshotValid=1" "candidateSelected=1" "attackExecuted=1" "threatIncreased=1" "victimRestored=1" "cleanup=1"; do
    if [[ "$f59b_recovery_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F59b Tank aggro-recovery assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F60a a recovered Tank retained a live hostile through at least two landed natural Core main-hand swings against the pre-seeded healer/DPS threat references; repeated Tank threat was measured from Core ThreatManager and no Engine/manual DealDamage call generated the tank swings." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F60a sustained natural Tank threat PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f60a_sustained_line="$(grep -F '[PartyBotSimulator] F60a sustained Tank threat:' "$LOG_FILE" | tail -n 1)"
for expected in "closeRange=1" "partyPressure=1" "landedSwingFloor=1" "victimRetained=1" "cleanup=1"; do
    if [[ "$f60a_sustained_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F60a sustained Tank threat assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F60b cast real Core Lesser Heal after each landed natural Tank main-hand swing, observed one heal-assist threat increase per cast on the active hostile, and retained the Tank as its victim." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F60b natural healing-threat PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f60b_healing_line="$(grep -F '[PartyBotSimulator] F60b natural healing threat:' "$LOG_FILE" | tail -n 1)"
for expected in "spell=2050" "healPerLandedSwing=1" "threatPerLandedSwing=1" "healerThreatIncreased=1" "victimRetained=1" "cleanup=1"; do
    if [[ "$f60b_healing_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F60b natural healing-threat assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F60c retained the Tank as Core's hostile victim through at least ten natural main-hand swings, repeated real DPS damage events and one triggered healer heal per landed swing while Tank threat stayed above healer and DPS threat." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F60c evolving party-pressure PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f60c_pressure_line="$(grep -F '[PartyBotSimulator] F60c evolving party pressure:' "$LOG_FILE" | tail -n 1)"
for expected in "naturalSwingFloor=1" "dpsPressureFloor=1" "threatLeadMaintained=1" "victimRetained=1" "cleanup=1"; do
    if [[ "$f60c_pressure_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F60c evolving party-pressure assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
swing_attempts="$(sed -n 's/.*swingAttempts=\([0-9][0-9]*\).*/\1/p' <<< "$f60c_pressure_line")"
if [[ ! "$swing_attempts" =~ ^[0-9]+$ ]] || (( swing_attempts < 10 || swing_attempts > 32 )); then
    echo "[PartyBotSimulator] F60c swing-attempt count is outside the bounded 10–32 window: ${swing_attempts:-missing}." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F61a a Tank already attacking one add selected a second live DPS-aggro add on a fresh five-Player snapshot, invalidated the cache between selection and attack, raised real Core threat above every competing party member's 130% ranged switch threshold including the healer, switched that add's actual victim to the Tank, preserved the first add's Tank victim and excluded the CC/Main Tank targets." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F61a Tank multi-target retarget PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f61a_retarget_line="$(grep -F '[PartyBotSimulator] F61a Tank multi-target retarget:' "$LOG_FILE" | tail -n 1)"
for expected in "initialSnapshot=1" "candidateSelected=1" "selectionExecuted=1" "selectionInvalidated=1" "freshSnapshot=1" "attackExecuted=1" "rangedSwitch=1" "strictThreatLead=1" "secondVictimSwitched=1" "oldVictimPreserved=1" "safetyVetoesHeld=1" "cleanup=1"; do
    if [[ "$f61a_retarget_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F61a Tank multi-target retarget assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F61b after F61a acquired a second add, the Tank independently selected a third live healer-aggro add, invalidated and rebuilt the five-Player snapshot between selection and attack, crossed the all-party 130% ranged threat threshold, switched the third add's actual Core victim to the Tank, preserved both earlier Tank victims and retained the CC/Main Tank vetoes." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F61b repeated multi-add Tank retarget PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f61b_churn_line="$(grep -F '[PartyBotSimulator] F61b repeated multi-add Tank retarget:' "$LOG_FILE" | tail -n 1)"
for expected in "thirdAddStarted=1" "initialSnapshot=1" "candidateSelected=1" "candidatePriority=320.0" "selectionExecuted=1" "selectionInvalidated=1" "freshSnapshot=1" "attackExecuted=1" "rangedSwitch=1" "threatIncreased=1" "strictThreatLead=1" "thirdVictimSwitched=1" "priorVictimsPreserved=1" "safetyVetoesHeld=1" "cleanup=1"; do
    if [[ "$f61b_churn_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F61b repeated multi-add Tank retarget assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F61c selected a fourth live healer-aggro add, removed it from the real Core Map before attack, rebuilt a complete snapshot without its GUID, emitted no stale target candidate or selected action, and preserved all three earlier Tank victims." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F61c stale-target removal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f61c_removal_line="$(grep -F '[PartyBotSimulator] F61c stale-target removal before attack:' "$LOG_FILE" | tail -n 1)"
for expected in "fourthAddStarted=1" "initialSnapshot=1" "candidateSelected=1" "candidatePriority=320.0" "selectionExecuted=1" "selectionInvalidated=1" "fourthAddDestroyed=1" "freshSnapshot=1" "fourthHostileAbsent=1" "staleAttackCandidateAbsent=1" "anyCandidateAbsent=1" "noSelectionAfterRemoval=1" "priorVictimsPreserved=1" "cleanup=1"; do
    if [[ "$f61c_removal_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F61c stale-target removal assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

f61d_stale_dispatch_line="$(grep -F '[PartyBotSimulator] F61d pre-evaluated stale attack dispatch:' "$LOG_FILE" | tail -n 1)"
for expected in "snapshotValid=1" "candidateSelected=1" "candidatePriority=320.0" "targetDestroyed=1" "dispatchAttempted=1" "candidateRejected=1" "noSideEffect=1" "priorVictimsPreserved=1" "cleanup=1"; do
    if [[ "$f61d_stale_dispatch_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F61d pre-evaluated stale-dispatch assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F61d evaluated a live core_attack_target candidate, removed its target from the real Core Map before ExecuteSelected, and the owning-Map command host rejected the retained GUID with attack_target_live_target_invalid without attack side effects or changes to earlier Tank victims." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F61d stale-dispatch PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f62a_taunt_line="$(grep -F '[PartyBotSimulator] F62a Warrior Taunt Core lifecycle:' "$LOG_FILE" | tail -n 1)"
for expected in "groupReady=1" "defensiveStanceKnown=1" "stanceReadyAfterReset=1" "stanceGcdAfterReset=0" "defensiveStanceCastAccepted=1" "tauntReadyAfterGcdReset=1" "tauntGcdAfterReset=0" "defensiveStanceApplied=1" "defensiveStanceForm=18" "spellKnown=1" "spellShape=1" "noDamageEffects=1" "victimThreatSeeded=1" "castAccepted=1" "targetSwitched=1" "threatNormalized=1" "auraApplied=1" "auraRemoved=1" "permanentThreatRetained=1" "cleanup=1"; do
    if [[ "$f62a_taunt_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F62a Warrior Taunt assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F62a entered real Core Defensive Stance, cast Vanilla Warrior Taunt against a hostile attacking a party member, observed Core switch the victim and normalize Tank threat, then removed the Taunt Aura and verified temporary threat cleanup without losing permanent threat." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F62a Warrior Taunt PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f62b_taunt_line="$(grep -F '[PartyBotSimulator] F62b Warrior Taunt Engine action:' "$LOG_FILE" | tail -n 1)"
for expected in "hostileLevelPinned=1" "hostileLevelAtDispatch=1" "hostileLevelPinnedAtDispatch=1" "tankUnarmedSkillMax=300" "tankUnarmedSkillPinned=1" "tankUnarmedSkillPinnedAtDispatch=1" "groupReady=1" "defensiveStanceAccepted=1" "defensiveStanceApplied=1" "snapshotValid=1" "spellProfileValid=1" "initialVictimSelected=1" "candidateSelected=1" "gcdInjected=1" "liveGcdRejected=1" "rejectionNoSideEffect=1" "refreshedCandidateSelected=1" "castAccepted=1" "targetSwitched=1" "threatNormalized=1" "auraApplied=1" "auraRemoved=1" "permanentThreatRetained=1" "cleanup=1"; do
    if [[ "$f62b_taunt_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F62b Warrior Taunt Engine assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F62b selected Warrior Taunt through the Engine, rejected a live GCD race without cast/threat side effects, then passed Core CastSpell victim switch, permanent threat normalization, Taunt Aura removal and cleanup." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F62b Warrior Taunt Engine action PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f62c_shadow_line="$(grep -F '[PartyBotSimulator] F62c Shadow Warrior Taunt diagnostics:' "$LOG_FILE" | tail -n 1)"
for expected in "candidateFound=1" "candidateSelected=1" "selectedStatus=11" "selectedResult=5" "executeSkipped=1" "selectedNoSideEffect=1" "rangeRejected=1" "rangeReason=warrior_taunt_out_of_range" "rangeNoSideEffect=1" "reservationsBefore=0" "reservationsAfterSkip=0" "reservationsAfterRange=0" "cleanup=1"; do
    if [[ "$f62c_shadow_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F62c Shadow Warrior Taunt diagnostic assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F62c selected the Shadow-only Warrior Taunt diagnostic against a real Core hostile, returned Skipped without cast/victim/threat/aura or reservation side effects, and rejected a stale snapshot through live Core out-of-range preflight." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F62c Shadow Warrior Taunt diagnostic PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: RegisterInitialNewEngineStrategies registered the production DpsAssistTrigger and detached select/attack actions; the Engine selected the Main Tank target ahead of healer peel, excluded a crowd-controlled hostile, and dispatched Core AttackTargetAction only after a fresh selected-target snapshot." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Production DpsAssist registry/selection/attack PASS marker missing." | tee -a "$LOG_FILE"
    exit 1
fi

dps_group_cc_line="$(grep -F '[PartyBotSimulator] DpsAssistGroupSnapshot:' "$LOG_FILE" | tail -n 1)"
for expected in "ccSpellKnown=1" "ccTargetTypeValid=1" "ccTargetCreatureType=7" "ccTargetInRange=1" "ccCastResult=255" "ccCastAccepted=1" "ccAuraApplied=1" "ccThreatSeeded=1" "ccSnapshotCaptured=1" "ccSelectRaceCandidate=1" "ccSelectRaceRejected=1" "ccSelectRaceNoSideEffect=1" "ccFreshSnapshotExcluded=1" "ccAttackRaceCandidate=1" "ccAttackRaceRejected=1" "ccAttackRaceNoSideEffect=1" "staleMainTankAssistCandidate=1" "staleMainTankAssistRejected=1" "staleMainTankAssistNoSideEffect=1"; do
    if [[ "$dps_group_cc_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] DpsAssistGroupSnapshot live-CC assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: real five-Player Group PartySnapshotBuilder captured a live Core Polymorph Aura, DpsAssistTrigger excluded the controlled hostile, stale select and attack candidates were rejected by final live Core CC preflight without side effects, a stale MainTank-assist attack was rejected after the MainTank changed target with no DPS side effects, and fresh target handoff completed with Group/session cleanup." "$LOG_FILE"; then
    echo "[PartyBotSimulator] DpsAssistGroupSnapshot live-CC PASS marker missing." | tee -a "$LOG_FILE"
    exit 1
fi

f59b_multi_hostile_line="$(grep -F '[PartyBotSimulator] F59b multi-hostile isolation:' "$LOG_FILE" | tail -n 1)"
for expected in "secondAddSeeded=1" "secondAddSnapshot=1" "secondAddCandidate=1" "secondAddPreserved=1" "recoverySecondAddCandidate=1" "recoverySecondAddPreserved=1"; do
    if [[ "$f59b_multi_hostile_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F59b multi-hostile isolation assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F59b saw two real live hostile adds from separate party members, prioritized healer aggro recovery over the secondary DPS add, and preserved the secondary add's actual Core victim through Tank acquisition and recovery." "$LOG_FILE" >/dev/null

f59a_tank_line="$(grep -F '[PartyBotSimulator] F59a Tank threat acquisition:' "$LOG_FILE" | tail -n 1)"
for expected in "productionRegistry=1" "roleInstalled=1" "snapshotValid=1" "hostilesComplete=1" "groupIdentity=1" "memberCount=1" "botRole=1" "healerPeelSnapshot=1" "mainTankTargetSnapshot=1" "mainTankThreatSeeded=1" "mainTankAssignmentPreserved=1" "healerThreatSeeded=1" "secondAddThreatSeeded=1" "secondAddSnapshot=1" "secondAddCandidate=1" "secondAddPreserved=1" "victimSkipped=1" "selectionExecuted=1" "selectionInvalidated=1" "freshSnapshot=1" "attackExecuted=1" "threatIncreased=1" "aggroEstablished=1" "cleanup=1"; do
    if [[ "$f59a_tank_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F59a Tank threat-acquisition assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

test_map_stage_line="$(grep -F '[PartyBotSimulator] Test-map stage matrix:' "$LOG_FILE" | tail -n 1)"

phase2c_scale_line="$(grep -F '[PartyBotSimulator] Group/Raid Phase 2c scale:' "$LOG_FILE" | tail -n 1)"
for expected in "mapCount=4" "mapCapacitySafe=1" "roster20=1" "partitions20=1" "unique20=1" "subgroups20=1" "roster40=1" "partitions40=1" "unique40=1" "subgroups40=1" "humans40=20" "bots40=20" "membershipAdvanced=1" "firstRemoved=1" "firstDetached=1" "firstAdded=1" "secondRemoved=1" "secondDetached=1" "secondAdded=1" "transferRebind=1" "membershipStable=1" "expiryUnknown=1" "freshEpoch=1" "boundedRows=1" "reducer20=1" "reducer40=1" "reducerTransfer=1" "reducerExpiry=1" "reducerRecovery=1" "botSnapshots20=1" "botSnapshots40=1" "botSnapshotsTransfer=1" "botSnapshotsPartialExpiry=1" "botSnapshotsRecovery=1" "cleanupRestore=1" "cleanup=1" "rows20=20" "rows40=40" "rowsAfterTransfer=40"; do
    if [[ "$phase2c_scale_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] Phase 2c 20/40-member multi-Map scale assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

# Epoch values are globally monotonic, but their absolute numbers may advance
# when another valid Group/Raid fixture publishes observations earlier in the
# same simulator process. Assert ordering, not historical fixture ordinals.
phase2c_epoch20="$(grep -Eo 'reducerEpoch20=[0-9]+' <<< "$phase2c_scale_line" | cut -d= -f2)"
phase2c_epoch40="$(grep -Eo 'reducerEpoch40=[0-9]+' <<< "$phase2c_scale_line" | cut -d= -f2)"
phase2c_epoch_transfer="$(grep -Eo 'reducerEpochTransfer=[0-9]+' <<< "$phase2c_scale_line" | cut -d= -f2)"
phase2c_epoch_expiry="$(grep -Eo 'reducerEpochExpiry=[0-9]+' <<< "$phase2c_scale_line" | cut -d= -f2)"
phase2c_epoch_recovery="$(grep -Eo 'reducerEpochRecovery=[0-9]+' <<< "$phase2c_scale_line" | cut -d= -f2)"
for epoch in "$phase2c_epoch20" "$phase2c_epoch40" "$phase2c_epoch_transfer" "$phase2c_epoch_expiry" "$phase2c_epoch_recovery"; do
    if [[ ! "$epoch" =~ ^[1-9][0-9]*$ ]]; then
        echo "[PartyBotSimulator] Phase 2c emitted a missing or invalid reducer epoch: '$epoch'." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if (( phase2c_epoch20 >= phase2c_epoch40 ||
      phase2c_epoch40 >= phase2c_epoch_transfer ||
      phase2c_epoch_transfer >= phase2c_epoch_expiry ||
      phase2c_epoch_expiry >= phase2c_epoch_recovery )); then
    echo "[PartyBotSimulator] Phase 2c reducer epochs are not strictly increasing: 20=$phase2c_epoch20 40=$phase2c_epoch40 transfer=$phase2c_epoch_transfer expiry=$phase2c_epoch_expiry recovery=$phase2c_epoch_recovery." | tee -a "$LOG_FILE"
    exit 1
fi
phase4_scale_line="$(grep -F '[PartyBotSimulator] Group/Raid Phase 4 cross-Map arbitration:' "$LOG_FILE" | tail -n 1)"
for expected in "authority20=1" "candidates20=8" "partitions20=4" "assignments20=2" "authority40=1" "candidates40=20" "partitions40=4" "assignments40=2" "singleAuthority=1" "transferLeaseRefreshed=1" "transferOwnerFound=1" "transferRebind=1" "partialFailClosed=1" "recovery=1" "retired=1"; do
    if [[ "$phase4_scale_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] Phase 4 cross-Map arbitration assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: one process-wide Group authority consumed one candidate batch from all four live Core Map partitions at 20 and 40 members; cross-Map contenders collapsed to deterministic unique target owners, Bot transfer fenced the previous binding, Partial expiry cancelled all assignments, Complete recovery reopened arbitration, and Group teardown retired the authority." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Phase 4 Core-backed cross-Map arbitration PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# Phase 5a must prove actual owner-addressed delivery in the Core-backed
# multi-Map Group fixture, not merely rely on pure authority unit tests.
phase5_owner_line="$(grep -F '[PartyBotSimulator] Group/Raid Phase 5a addressed delivery:' "$LOG_FILE" | tail -n 1)"
for expected in "prepared=1" "wrongOwnerRejected=1" "ownerDelivery=1" "inFlight=1" "rebindCancelled=1" "staleBindingRejected=1" "staleTerminalRejected=1" "hostileCleaned=1"; do
    if [[ "$phase5_owner_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] Phase 5a addressed-delivery assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: a real Core Bot received only its own AddOwnership assignment, the owning-Map NewEngine host marked it InFlight after live same-Map victim validation, and cross-Map actor rebind cancelled the prior assignment and rejected both delayed old-binding Succeeded/Interrupted events." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Phase 5a Core-backed owner-delivery PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
# Phase 5b verifies owning-Map pre-start rejection, lease renewal and expiry,
# late-terminal fencing, reacquisition, Group membership retirement/rejoin and
# the Core-backed Succeeded/Interrupted terminals.
phase5b_owner_line="$(grep -F '[PartyBotSimulator] Group/Raid Phase 5b owner lifecycle slices:' "$LOG_FILE" | tail -n 1)"
for expected in "ownerPreflightRejected=1" "leaseRenewal=1" "leaseExpiry=1" "expiredTerminalRejected=1" "postExpiryReacquired=1" "membershipRetired=1" "staleMembershipTerminalRejected=1" "membershipRestored=1" "coreTerminals=1" "ownerScale5=1" "ownerScale20=1" "ownerScale40=1" "scaleMembershipRestored=1"; do
    if [[ "$phase5b_owner_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] Phase 5b owner-lifecycle assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: the owning-Map Bot rejected stale pre-start work after a live victim change, reacquired the slot through fresh Group/Raid arbitration, renewed then safely expired an InFlight lease, rejected late Succeeded terminals after expiry and membership retirement, rejoined the complete 40-member roster with a new membership generation, and retained a fresh InFlight owner assignment for the separate cross-Map binding fence; Core target-death/target-drift terminals passed; the separate Phase 5c fixture verifies the real Core Failed action/result correlation without ending the Group/Raid assignment." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Phase 5b owner-lifecycle PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: one real Core Bot received and completed its exact-owner AddOwnership work at 5-, 20- and 40-member Group sizes through one shared Group/Raid authority and the same owning-Map PartyBotAI; each slice observed all four Map partitions, entered InFlight, reported Core target-death Succeeded and rejected an exact terminal replay as Duplicate." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Phase 5b Core-backed owner 5/20/40 scale PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
# The Phase 5c disposable Smite target must be a bounded, no-Holy-resistance
# fixture. Natural Core SPELL_MISS_RESIST terminals may retry only eight times,
# each with a fresh ActionId while preserving the same InFlight responsibility.
phase5c_diagnostics="$(grep -F '[PartyBotSimulator] Group/Raid Phase 5c dispatch diagnostics:' "$LOG_FILE" | tail -n 1)"
for expected in "holyResistance=0" "impactBaselineSafe=1" "resistRetries="; do
    if [[ "$phase5c_diagnostics" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] Phase 5c deterministic Core Smite fixture missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
phase5c_resist_retries="$(sed -n 's/.*resistRetries=\([0-9][0-9]*\).*/\1/p' <<< "$phase5c_diagnostics")"
if [[ -z "$phase5c_resist_retries" ]] || (( phase5c_resist_retries > 8 )); then
    echo "[PartyBotSimulator] Phase 5c Core resist retry count outside the bounded 0..8 range: ${phase5c_resist_retries:-missing}." | tee -a "$LOG_FILE"
    exit 1
fi

phase5_final_line="$(grep -F '[PartyBotSimulator] Group/Raid Phase 5 lifecycle result:' "$LOG_FILE" | tail -n 1)"
for expected in "passed=1" "cleanup=1" "phase4=1" "phase5a=1" "phase5b=1"; do
    if [[ "$phase5_final_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] Phase 5 lifecycle final-result assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

# 7C.6d proves that a globally addressed Heal reaches only its owning
# Map-local Bot, remains pending on a real Core insufficient-power preflight
# veto, and is acknowledged without dispatching a Core cast in this phase.
phase6d_preparation_line="$(grep -F '[PartyBotSimulator] Group/Raid 7C.6d preparation:' "$LOG_FILE" | tail -n 1)"
for expected in "botEntry=1" "healerAI=1" "spell=2050" "roster=1" "rows=40" "partitions=9/10/11/10" "owner=1" "recipient=1" "profile=1" "manaReady=1"; do
    if [[ "$phase6d_preparation_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] 7C.6d owning-Map Heal preparation missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
phase6d_authority_line="$(grep -F '[PartyBotSimulator] Group/Raid 7C.6d authority arbitration:' "$LOG_FILE" | tail -n 1)"
for expected in "accepted=1" "owner=1" "secondOwner=1" "distinctSlots=1" "healCandidates=2" "uniqueTargets=1" "binding=1" "target=1" "spell=2050"; do
    if [[ "$phase6d_authority_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] 7C.6d Heal authority arbitration missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
phase6d_heal_line="$(grep -F '[PartyBotSimulator] Group/Raid 7C.6d owning-Map Heal receipt/preflight:' "$LOG_FILE" | tail -n 1)"
for expected in "prepared=1" "transientPreflightDeferred=1" "ownerStart=1" "noCoreCastSideEffects=1"; do
    if [[ "$phase6d_heal_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] 7C.6d owning-Map Heal receipt/preflight assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: 7C.6d delivered one exact-owner Priest Heal assignment to the owning Map; a real Core insufficient-power preflight veto left it Assigned, restoring Mana moved it to InFlight, and the receipt/preflight path did not cast, heal or spend Mana." "$LOG_FILE"; then
    echo "[PartyBotSimulator] 7C.6d Core-backed Heal receipt/preflight PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# 7C.6e must be a genuine stationary-caster Core Heal, not a successful
# dispatch followed by a movement-driven Core interrupt.
phase6e_heal_line="$(grep -F '[PartyBotSimulator] Group/Raid 7C.6e real Heal CoreAction lifecycle:' "$LOG_FILE" | tail -n 1)"
for expected in "stationary=1" "dispatched=1" "exactCoreSpellBound=1" "healEffect=1" "succeededTerminal=1" "wrongActionRejected=1" "duplicateTerminal=1"; do
    if [[ "$phase6e_heal_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] 7C.6e real Core Heal lifecycle missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: the real PriestDirectHealAction received a coordinator-issued Engine ActionId, bound that exact Root Core Spell to the unique owning-Map InFlight Heal assignment, healed its Group recipient, and fed Core's genuine Succeeded terminal back to the Group authority; wrong-action replay was rejected and exact terminal replay was Duplicate." "$LOG_FILE"; then
    echo "[PartyBotSimulator] 7C.6e Core Heal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# 7C.6h adds 20-member/four-Map candidate-production and additive-slot coverage.
phase6h20_line="$(grep -F '[PartyBotSimulator] Group/Raid 7C.6h 20-member four-Map Heal producer overlap:' "$LOG_FILE" | tail -n 1)"
for expected in "producer=1" "healCandidates=2" "uniqueTargets=1" "distinctSlots=1" "bothOwnersAssigned=1"; do
    if [[ "$phase6h20_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] 7C.6h 20-member Heal producer overlap missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: the 20-member/four-Map Group-wide Heal producer allocated two distinct same-recipient slots to two exact Priest Bot owners under one Group assignment authority; each owner retained its own Assigned generation." "$LOG_FILE"; then
    echo "[PartyBotSimulator] 7C.6h 20-member Heal producer overlap PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# 7C.6h also requires two actual Root Core Heal dispatch/effect/terminal
# correlations; producer cardinality alone is not an execution acceptance.
phase6h20_core_line="$(grep -F '[PartyBotSimulator] Group/Raid 7C.6h 20-member four-Map Heal Core overlap:' "$LOG_FILE" | tail -n 1)"
for expected in "firstStarted=1" "firstActionBound=1" "firstHealEffect=1" "firstSucceeded=1" "firstEventReaped=1" "secondStarted=1" "secondActionBound=1" "secondHealEffect=1" "secondSucceeded=1" "secondEventReaped=1" "distinctActionIds=1" "distinctAssignmentIds=1" "crossOwnerRejected=1" "assignmentsPreserved=1"; do
    if [[ "$phase6h20_core_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] 7C.6h 20-member real Core Heal overlap missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: the 20-member/four-Map Group executed two genuine Root Core Heals for two distinct additive same-recipient slots through their exact owning Priest Bots; each ActionId/AssignmentId/Generation matched its own Succeeded terminal, both cross-owner terminal attempts were rejected, both assignments preserved their own success, and both finished Core SpellEvents/current-spell slots were reaped before the Bot actors were reused." "$LOG_FILE"; then
    echo "[PartyBotSimulator] 7C.6h two-real-Heal Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# 7C.6f validates additive allocation from the real Group-wide Heal producer.
phase6f_additive_line="$(grep -F '[PartyBotSimulator] Group/Raid 7C.6f 40-member four-Map additive Heal assignments:' "$LOG_FILE" | tail -n 1)"
for expected in "producer=1" "healCandidates=2" "uniqueTargets=1" "distinctOwners=1" "distinctSlots=1" "primaryCoreSucceeded=1" "secondStillAssigned=1"; do
    if [[ "$phase6f_additive_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] 7C.6f Group-wide additive Heal producer/runtime missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: the real Group-wide Heal candidate producer allocated two distinct same-recipient coverage slots to two Priest Bots on one owning Map inside a 40-member/four-Map Raid; one Bot completed a real Core Heal/Group terminal while the other Bot's independent slot remained Assigned." "$LOG_FILE"; then
    echo "[PartyBotSimulator] 7C.6f additive Heal producer PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# 7C.6g proves that the second additive owner also executes a real Core Heal.
# Each owner's ActionId must be fenced to its own assignment generation.
phase6g_second_heal_line="$(grep -F '[PartyBotSimulator] Group/Raid 7C.6g second real Heal:' "$LOG_FILE" | tail -n 1)"
for expected in "ownerInitialized=1" "snapshotInvalidated=1" "coordinatorReady=1" "ownerStarted=1" "actionDispatched=1" "exactCoreSpellBound=1" "healEffect=1" "succeededTerminal=1" "crossOwnerRejected=1" "firstAssignmentPreserved=1"; do
    if [[ "$phase6g_second_heal_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] 7C.6g second real Heal lifecycle missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: the second addressed Priest Bot started and completed its own real Root Core Heal; its ActionId/AssignmentId/Generation terminal was independent, each owner's ActionId was rejected against the other slot, and the first Heal assignment retained its own successful terminal." "$LOG_FILE"; then
    echo "[PartyBotSimulator] 7C.6g independent second Core Heal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# 7C.6i: require two further real Root Heal dispatches on the addressed
# Group assignment, one ending in Core CheckPower Failed and one in Core
# InterruptSpell Interrupted. Both nested terminals must preserve the InFlight
# responsibility, correlate exact identities, reject wrong-action/replay and
# leave no pending Core SpellEvent or health gain.
phase6i_heal_line="$(grep -F '[PartyBotSimulator] Group/Raid 7C.6i real Heal Core terminals:' "$LOG_FILE" | tail -n 1)"
for expected in "failedDispatched=1" "failedBound=1" "failedTerminal=1" "failedNoHeal=1" "failedReplay=1" "failedWrongAction=1" "interruptedDispatched=1" "interruptedBound=1" "interruptedTerminal=1" "interruptedNoHeal=1" "interruptedReplay=1" "interruptedWrongAction=1" "spellEventsReaped=1" "assignmentPreserved=1"; do
    if [[ "$phase6i_heal_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] 7C.6i genuine Group Heal terminal lifecycle missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: the real PriestDirectHealAction dispatched two separate Root Core Heals on one Group/Raid InFlight assignment; cast-time Core CheckPower failure produced the exact Failed terminal, Core InterruptSpell produced the exact Interrupted terminal, both ActionId/AssignmentId/Generation correlations were preserved, wrong-action attempts were rejected, exact replays were Duplicate, and both SpellEvents were reaped without applying a Heal effect." "$LOG_FILE"; then
    echo "[PartyBotSimulator] 7C.6i Core Heal Failed/Interrupted PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# 7C.6j holds an actual pre-rebind Root Heal Core SpellEvent across same-GUID
# Map detach/re-add, publishes a successor Group/Raid Heal assignment, then
# requires the old Failed terminal to be rejected without changing that slot.
phase6j_heal_line="$(grep -F '[PartyBotSimulator] Group/Raid 7C.6j real Heal terminal after Bot rebind:' "$LOG_FILE" | tail -n 1)"
for expected in "oldDispatched=1" "oldBound=1" "mapDetached=1" "mapReadded=1" "bindingAdvanced=1" "membershipStable=1" "oldAssignmentCancelled=1" "successorCandidate=1" "successorAssigned=1" "spellSurvivedRebind=1" "lateFailedTerminal=1" "lateTerminalRejected=1" "noHeal=1" "successorPreserved=1" "spellEventReaped=1" "pendingCleared=1"; do
    if [[ "$phase6j_heal_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] 7C.6j stale Heal terminal fencing after Bot rebind missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: a real addressed Root Core Heal remained pending across Map::Remove(false)/Map::Add for the same Bot GUID; the new MemberBindingGeneration cancelled only its predecessor assignment, the Group-wide Heal producer/arbitrator issued a fresh successor slot, and the old cast's actual delayed Failed terminal was captured and fenced as StaleOwnerBinding without applying healing or changing any successor slot/action/terminal fields; the FINISHED SpellEvent was reaped and the predecessor pending correlation cleared." "$LOG_FILE"; then
    echo "[PartyBotSimulator] 7C.6j actual delayed Heal terminal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

phase2c_min_map_capacity="$(printf '%s\n' "$phase2c_scale_line" | sed -nE 's/.*minMapCapacity=([0-9]+).*/\1/p')"
if [[ -z "$phase2c_min_map_capacity" || "$phase2c_min_map_capacity" -lt 11 ]]; then
    echo "[PartyBotSimulator] Phase 2c scale fixture did not prove at least eleven player slots on every Map." | tee -a "$LOG_FILE"
    exit 1
fi
phase2c_elapsed_ms="$(printf '%s\n' "$phase2c_scale_line" | sed -nE 's/.*elapsedMs=([0-9]+).*/\1/p')"
if [[ -z "$phase2c_elapsed_ms" || "$phase2c_elapsed_ms" -ge 45000 ]]; then
    echo "[PartyBotSimulator] Phase 2c scale fixture exceeded its 45-second bounded runtime." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: real Core Groups with mixed human/Bot WorldSessions grew from 20 to 40 members across four raid Maps; one Group/Raid reducer combined all Map cursors, every Map-local PartySnapshot and DecisionContext observed the same Group-wide epoch, Partial/Unknown expiry was preserved, Complete recovery advanced the epoch, and all 40 rows and fixture objects were cleaned up." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Group/Raid Phase 2c 20/40-member multi-Map Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f66m_cc_line="$(grep -F '[PartyBotSimulator] F66m Core CC action:' "$LOG_FILE" | tail -n 1)"
for expected in "selected=1" "dispatched=1" "spellBound=1" "alwaysHitApplied=1" "spellRowRestored=1" "auraApplied=1" "terminalReleased=1" "lateDenied=1" "cleanup=1"; do
    if [[ "$f66m_cc_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F66m deterministic Core CC lifecycle missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

for expected in "playerHeal=1" "smiteDamage=1" "dpsGroupSnapshot=1" "tankTauntCore=1" "tankThreatAcquisition=1" "tankAggroRecovery=1" "tankSustainedThreat=1" "tankSustainedPressure=1" "tankMultiTargetRetarget=1" "tankMultiTargetChurn=1" "tankMultiTargetRemoval=1" "tankMultiTargetStaleDispatch=1" "groupRaidScale=1" "groupRaidCoordination=1" "groupRaidHeal=1"; do
    if [[ "$test_map_stage_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] Test-map stage matrix missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

f53a_priest_state_line="$(grep -F '[PartyBotSimulator] F53a Priest healer spell snapshot:' "$LOG_FILE" | tail -n 1)"
for expected in rankOne=1 rankTwo=1 spellbookCaptured=1 sortedUnique=1 coreManaCosts=1 selector=1; do
    if [[ "$f53a_priest_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F53a Priest spell snapshot assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
f53b_priest_state_line="$(grep -F '[PartyBotSimulator] F53b Priest direct heal Core action:' "$LOG_FILE" | tail -n 1)"
for expected in snapshot=1 encounterStarted=1 possible=1 useful=1 engineThreatVeto=1 livePreflight=1 unaddressedAssignmentRejected=1 aoeHealRejected=1 castAccepted=1 castCompleted=1 manaSpent=1 terminalMatched=1; do
    if [[ "$f53b_priest_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F53b Priest direct-heal runtime assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: real Core Priest Inspiration aura on the healer vetoes the direct-heal threat estimate with no impacts; after aura removal the component-only estimate is restored." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F53c direct-heal proc-closure PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: PriestDirectHealAction failed closed in Engine before the Core bridge without a Group/Raid Heal assignment and rolled back its reservation;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F53b Priest direct-heal Core action PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54d_timeline_state_line="$(grep -F '[PartyBotSimulator] F54d Core healing timeline capture:' "$LOG_FILE" | tail -n 1)"
for expected in directTimerCaptured=1 snapshotDirectEventCaptured=1 hotTimerCaptured=1 snapshotHotEventsCaptured=1; do
    if [[ "$f54d_timeline_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54d Core timeline assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54d copied the live Core direct-heal remaining cast timer and the real Renew aura first-tick timer, period and remaining tick count into bounded value-only snapshot fields." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54d Core healing timeline PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54d_effective_state_line="$(grep -F '[PartyBotSimulator] F54d Core effective healing:' "$LOG_FILE" | tail -n 1)"
for expected in directActualCaptured=1 directOneHealthCap=1 hotTickCaptured=1 concurrentHealingCaptured=1 concurrentAttributionUnknown=1; do
    if [[ "$f54d_effective_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54d actual effective-healing assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54d measured a real Core direct-cast health gain, exact DealHeal overheal at a one-health deficit, an actual Renew tick and its conservative overheal lower bound, and aggregate same-time concurrent-heal effective gain/overheal without per-caster attribution." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54d Core effective-healing PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54d_effective_state_line="$(grep -F '[PartyBotSimulator] F54d Core effective healing:' "$LOG_FILE" | tail -n 1)"
for expected in directActualCaptured=1 directOneHealthCap=1 hotTickCaptured=1 concurrentHealingCaptured=1 concurrentAttributionUnknown=1; do
    if [[ "$f54d_effective_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54d actual effective-healing assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54d measured a real Core direct-cast health gain, exact DealHeal overheal at a one-health deficit, an actual Renew tick and its conservative overheal lower bound, and aggregate same-time concurrent-heal effective gain/overheal without per-caster attribution." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54d Core effective-healing PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54d_damage_interleaving_line="$(grep -F '[PartyBotSimulator] F54d Core damage interleaving:' "$LOG_FILE" | tail -n 1)"
for expected in captured=1 firstHeal=40 coreDamage=30 secondHeal=40 projectedEffective=80 projectedDamage=30 projectedOverheal=0; do
    if [[ "$f54d_damage_interleaving_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54d damage-interleaving assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54d matched two real Core DealHeal applications with a real Core SELF_DAMAGE DealDamage event between them; explicit distinct-time arrivals reproduced the observed health." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54d Core damage-interleaving PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54d_hostile_interleaving_line="$(grep -F '[PartyBotSimulator] F54d hostile damage interleaving:' "$LOG_FILE" | tail -n 1)"
for expected in captured=1 firstCast=1 hostileDamage=30 secondCast=1 healRefs=2 flatThreatZero=1 healthMatches=1 threatMatches=1 projectedDamage=30 projectedOverheal=0; do
    if [[ "$f54d_hostile_interleaving_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54d hostile damage interleaving assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54d matched two non-triggered Core Lesser Heal casts with a real hostile Creature DealDamage event between them; observed health and both hostile assist-threat deltas matched the projection." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54d hostile damage/Heal interleaving PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54i_line="$(grep -F '[PartyBotSimulator] F54i same-timestamp Core Heal/Damage ordering:' "$LOG_FILE" | tail -n 1)"
for expected in "captured=1" "coreOrder=1" "sameTimestamp=1" "projectionRejected=1" "firstHeal=40" "damage=30" "secondHeal=40"; do
    if [[ "$f54i_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54i same-timestamp Core Heal/Damage assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54i observed real Core DealHeal -> SELF_DAMAGE DealDamage -> DealHeal mutations within one WorldTimer millisecond and rejected the indistinguishable mixed Heal/Damage timeline instead of inventing an order." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54i same-timestamp fail-closed PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54j_line="$(grep -F '[PartyBotSimulator] F54j snapshot-after-pushback/interruption:' "$LOG_FILE" | tail -n 1)"
for expected in "captured=1" "spellEligible=1" "castAccepted=1" "preSnapshot=1" "casterDamage=1" "timerIncreased=1" "postPushbackSnapshot=1" "interrupted=1" "postInterruptSnapshot=1" "noStaleHealCredit=1" "targetUnchanged=1" "cleanup=1"; do
    if [[ "$f54j_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54j pushback/interruption assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54j observed Core DAMAGE_PUSHBACK extend an in-flight Priest Lesser Heal, refreshed the value-only snapshot to the live timer, then interrupted the spell and confirmed the fresh snapshot emitted no stale heal credit." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54j snapshot-after-pushback/interruption PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f54v_line="$(grep -F '[PartyBotSimulator] F54v queued instant direct-heal timeline:' "$LOG_FILE" | tail -n 1)"
for expected in "rowReady=1" "castAccepted=1" "queuedPreparing=1" "zeroTimer=1" "snapshotCaptured=1" "timelineCaptured=1" "zeroArrival=1" "spellEventQueued=1" "impactCompleted=1" "actualHeal=1" "spellEventReaped=1" "cleanup=1"; do
    if [[ "$f54v_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54v queued instant direct-heal assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54v captured Vanilla Desperate Prayer (19236) as a real non-Engine PREPARING spell with a zero timer, retained its direct-heal event at arrivalMs=0, then let Core's queued SpellEvent apply the heal and reap normally." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54v Core-backed instant-heal timeline PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f55g_line="$(grep -F '[PartyBotSimulator] F55g real Core HealReservation terminal/resource matrix:' "$LOG_FILE" | tail -n 1)"
for expected in "rowReady=1" "decoyRowsSeeded=1" "failedCastAccepted=1" "failedTraceBound=1" "failedGcdAdded=1" "failedTerminalFailed=1" "failedReservationReleased=1" "failedOtherRowsPreserved=1" "failedNoHeal=1" "failedManaPreserved=1" "failedCooldownReady=1" "failedGcdRetained=1" "failedEventReaped=1" "interruptedCastAccepted=1" "interruptedTraceBound=1" "interruptedTerminalInterrupted=1" "interruptedReservationReleased=1" "interruptedOtherRowsPreserved=1" "interruptedNoHeal=1" "interruptedManaUnchanged=1" "interruptedCooldownReady=1" "interruptedGcdReset=1" "interruptedEventReaped=1" "cleanup=1" "recoveryTimeRestored=1"; do
    if [[ "$f55g_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55g HealReservation/resource assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F55g real Core Failed and Interrupted Lesser Heal (2050) terminals released only their exact HealReservation, preserved decoy reservations, and exhibited Core Mana/GCD/cooldown outcomes without healing." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F55g Core HealReservation terminal/resource PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi


f55n_line="$(grep -F '[PartyBotSimulator] F55n Core pending-heal timeout and late terminal:' "$LOG_FILE" | tail -n 1)"
for expected in "castAccepted=1" "traceBound=1" "noTerminalBeforeExpiry=1" "reservationExpiredBeforeTerminal=1" "spellStillPendingAfterExpiry=1" "successorReservationCreated=1" "lateTerminalMatched=1" "successorReservationPreserved=1" "noHealOrManaSpend=1" "spellEventReaped=1" "cleanup=1"; do
    if [[ "$f55n_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55n Core no-terminal timeout assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F55n held a real Core Priest Lesser Heal SpellEvent pending without a terminal, expired its HealReservation first, allowed another owner to reserve the target, and proved the late Interrupted terminal preserved that successor reservation before normal Core event cleanup." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F55n Core no-terminal timeout PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi


f55o_line="$(grep -F '[PartyBotSimulator] F55o Core encounter teardown with pending HealReservation:' "$LOG_FILE" | tail -n 1)"
for expected in "castAccepted=1" "traceBound=1" "oldReservationSeeded=1" "encounterClosed=1" "oldReservationReleased=1" "spellStillPendingAfterTeardown=1" "successorEncounterStarted=1" "successorReservationCreated=1" "lateTerminalMatched=1" "successorReservationPreserved=1" "noHealOrManaSpend=1" "spellEventReaped=1" "cleanup=1"; do
    if [[ "$f55o_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55o Core encounter-teardown assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F55o closed an encounter while a real Core Priest Lesser Heal remained pending, opened a successor encounter, and verified the old Interrupted terminal could not remove the successor encounter's HealReservation." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F55o Core encounter-teardown PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi


f55p_line="$(grep -F '[PartyBotSimulator] F55p live Group-member removal HealReservation cleanup:' "$LOG_FILE" | tail -n 1)"
for expected in "rowsSeeded=1" "removeSucceeded=1" "memberStillLive=1" "rosterRebuilt=1" "targetRowsReleased=1" "leavingOwnerRowsReleased=1" "unrelatedTargetPreserved=1" "groupRestored=1" "cleanup=1"; do
    if [[ "$f55p_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55p live Group-member removal assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F55p after a real live same-Map Group::RemoveMember, PartySnapshotBuilder reconciled the live roster before reusing its fresh cache, released target/owner HealReservations, preserved an unrelated target, and restored the Group roster." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F55p live Group-member removal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

phase2c_map_collector_line="$(grep -F '[PartyBotSimulator] Group/Raid Phase 2c Map collector:' "$LOG_FILE" | tail -n 1 || true)"
if [[ -z "$phase2c_map_collector_line" ]]; then
    echo "[PartyBotSimulator] The Phase 2c live Core Map collector summary was not found." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in "rowsSeeded=1" "freshSnapshotBefore=1" "mapRemoveSucceeded=1" "memberStillGrouped=1" "noPartyBotAI=1" "mapIdentityValid=1" "bindingInvalidated=1" "bindingReissued=1" "partitionIdentityStable=1" "partitionCaptured=1" "valuesMatch=1" "partialOnDetach=1" "freshAfterRebind=1" "staleBindingRejected=1" "rosterRebuilt=1" "targetRowsReleased=1" "leavingOwnerRowsReleased=1" "unrelatedTargetPreserved=1" "mapRestored=1" "groupPreserved=1" "cleanup=1"; do
    if [[ "$phase2c_map_collector_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] Phase 2c Map collector assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: Group/Raid Phase 2c exercised the real Core Map::Update collector: all five Group members' value observations matched their live Players, Map::Remove made only the departing binding Partial/tombstoned, Map::Add issued a fresh binding and complete frame, and a delayed old-binding frame was rejected without replacing the fresh partition; the Group slot remained intact and all fixture state was restored." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The dedicated Phase 2c live Map collector PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi


f54k_line="$(grep -F '[PartyBotSimulator] F54k random HoT tick bounds:' "$LOG_FILE" | tail -n 1)"
for expected in "auraApplied=1" "fractional=1" "snapshotCaptured=1" "timelineCaptured=1" "projectedBounds=1" "tickObserved=1" "actualInBounds=1" "cleanup=1"; do
    if [[ "$f54k_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54k random HoT assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54k represented Core rand_ditheru periodic healing as per-tick lower/upper bounds and observed a real fractional Renew tick inside that interval." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54k random HoT interval PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54l_line="$(grep -F '[PartyBotSimulator] F54l school-aware absorbs:' "$LOG_FILE" | tail -n 1)"
for expected in "shieldApplied=1" "castAccepted=1" "weakenedSoulClear=1" "snapshotCaptured=1" "allSchoolExcluded=1" "frostNoMatch=1" "fireMatched=1" "depletion=1" "timelineMatches=1" "healthMatches=1" "cleanup=1"; do
    if [[ "$f54l_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54l school-absorb assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54l captured a real Fire-only School Absorb Aura, ignored it for Frost damage, consumed it for Fire damage and matched Core health/absorb results." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54l school-aware absorb PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# Core log lines carry ANSI colors; strip them before parsing numeric fields.
f54m_line="$(grep -F '[PartyBotSimulator] F54m bounded child-chain depth/loop guard:' "$LOG_FILE" | tail -n 1 | sed -E 's/\x1B\[[0-9;]*[[:alpha:]]//g')"
for expected in "rowReady=1" "castLimit=4" "configApplied=1" "baselineAuraAttached=1" "baselineCast=1" "baselineTargets=5" "baselineAuraRemoved=1" "auraAttached=1" "rootCast=1" "fourthTargets=5" "threatMatched=1" "auraRemoved=1" "auraRowsRestored=1" "spellRowsRestored=1" "configRestored=1" "healthRestored=1" "guardExpected=5"; do
    if [[ "$f54m_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54m child-chain guard assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
f54m_fourth_gains="$(sed -n 's/.* fourthGain=\([0-9][0-9/]*\)\.*/\1/p' <<< "$f54m_line")"
IFS='/' read -r -a f54m_gain_values <<< "$f54m_fourth_gains"
if [[ ${#f54m_gain_values[@]} -ne 5 ]]; then
    echo "[PartyBotSimulator] F54m expected five explicit fourth-stage healing deltas, found '$f54m_fourth_gains'." | tee -a "$LOG_FILE"
    exit 1
fi
for gain in "${f54m_gain_values[@]}"; do
    if ! [[ "$gain" =~ ^[0-9]+$ ]] || (( gain <= 10 )); then
        echo "[PartyBotSimulator] F54m expected each fourth-stage Player heal delta to exceed 10, found '$gain'." | tee -a "$LOG_FILE"
        exit 1
    fi
done

# Independently recheck the logged baseline and incremental Core threat values,
# rather than trusting only the fixture's C++ threatMatched boolean.
f54m_baseline_threats="$(grep -oE 'baselineThreat=[0-9]+([.][0-9]+)?/[0-9]+([.][0-9]+)?' <<< "$f54m_line" | cut -d= -f2)"
f54m_expected_fourth="$(grep -oE 'expectedFourthThreat=[0-9]+([.][0-9]+)?' <<< "$f54m_line" | cut -d= -f2)"
f54m_observed_fourth="$(grep -oE 'observedFourthThreat=[0-9]+([.][0-9]+)?/[0-9]+([.][0-9]+)?' <<< "$f54m_line" | cut -d= -f2)"
IFS='/' read -r f54m_baseline0 f54m_baseline1 <<< "$f54m_baseline_threats"
IFS='/' read -r f54m_observed0 f54m_observed1 <<< "$f54m_observed_fourth"
if [[ -z "$f54m_baseline0" || -z "$f54m_baseline1" ||
      -z "$f54m_expected_fourth" || -z "$f54m_observed0" || -z "$f54m_observed1" ]]; then
    echo "[PartyBotSimulator] F54m numeric threat diagnostics are missing or malformed." | tee -a "$LOG_FILE"
    exit 1
fi
if ! awk -v b0="$f54m_baseline0" -v b1="$f54m_baseline1" \
        -v expected="$f54m_expected_fourth" \
        -v o0="$f54m_observed0" -v o1="$f54m_observed1" \
        'BEGIN {
            if (b0 < 0 || b1 < 0 || expected <= 0 || o0 < 0 || o1 < 0) exit 1;
            if ((o0 - expected > 0.5) || (expected - o0 > 0.5) ||
                (o1 - expected > 0.5) || (expected - o1 > 0.5)) exit 1;
        }'; then
    echo "[PartyBotSimulator] F54m baseline/expected/observed threat values failed numeric parity." | tee -a "$LOG_FILE"
    exit 1
fi

f54n_line="$(grep -F '[PartyBotSimulator] F54n deferred instant-heal recipient race:' "$LOG_FILE" | tail -n 1 | sed -E 's/\x1B\[[0-9;]*[[:alpha:]]//g')"
for expected in "rowReady=1" "hostilesCreated=1" "hostilesCleaned=1" "aiRestored=1" "livePreflight=1" "wrongRecipientRejected=1" "estimateUnknown=1" "snapshotMatches=1" "impacts=0" "componentImpacts=2" "targetRefs=2" "uniqueHostiles=2" "procVeto=1" "procAuraRemoved=1" "procFlagsRestored=1" "castTimeUnknown=1" "aoeRejected=1" "castStarted=1" "eventDeferred=1" "lateRecipientAdded=1" "lateRecipientUnpredicted=1" "lateRecipientThreatApplied=1" "healApplied=1" "threatBoundsMatched=1" "stateRestored=1" "spellListRestored=1"; do
    if [[ "$f54n_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54n deferred-recipient fail-closed assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
f54n_event_updates="$(grep -oE 'eventUpdates=[0-9]+' <<< "$f54n_line" | cut -d= -f2)"
if ! [[ "$f54n_event_updates" =~ ^[0-9]+$ ]] || (( f54n_event_updates < 1 || f54n_event_updates > 20 )); then
    echo "[PartyBotSimulator] F54n expected 1..20 bounded Core Unit::Update ticks to process the instant SpellEvent, found '$f54n_event_updates'." | tee -a "$LOG_FILE"
    exit 1
fi
f54n_expected="$(grep -oE 'expectedThreat=[0-9]+([.][0-9]+)?/[0-9]+([.][0-9]+)?' <<< "$f54n_line" | cut -d= -f2)"
f54n_actual="$(grep -oE 'actualThreat=[-]?[0-9]+([.][0-9]+)?/[-]?[0-9]+([.][0-9]+)?' <<< "$f54n_line" | cut -d= -f2)"
IFS='/' read -r f54n_expected0 f54n_expected1 <<< "$f54n_expected"
IFS='/' read -r f54n_actual0 f54n_actual1 <<< "$f54n_actual"
if [[ -z "$f54n_expected0" || -z "$f54n_expected1" || -z "$f54n_actual0" || -z "$f54n_actual1" ]]; then
    echo "[PartyBotSimulator] F54n numeric threat bounds are missing or malformed." | tee -a "$LOG_FILE"
    exit 1
fi
f54n_late_recipient_threat="$(grep -oE 'lateRecipientThreat=[0-9]+([.][0-9]+)?' <<< "$f54n_line" | cut -d= -f2)"
if ! [[ "$f54n_late_recipient_threat" =~ ^[0-9]+([.][0-9]+)?$ ]]; then
    echo "[PartyBotSimulator] F54n late-recipient threat value is missing or malformed." | tee -a "$LOG_FILE"
    exit 1
fi
if ! awk -v e0="$f54n_expected0" -v e1="$f54n_expected1" \
        -v a0="$f54n_actual0" -v a1="$f54n_actual1" \
        -v late="$f54n_late_recipient_threat" \
        'BEGIN {
            if (e0 <= 0 || e1 <= 0 || a0 < -0.5 || a1 < -0.5 || late <= 0.5) exit 1;
            if (a0 > e0 + 0.5 || a1 > e1 + 0.5) exit 1;
        }'; then
    echo "[PartyBotSimulator] F54n observed Core threat/late-recipient values failed numeric closure checks." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F54n kept the instant self-heal threat forecast Unknown, accepted only the caster target and rejected a different injured same-Group recipient in owning-Map Bot preflight before Core dispatch; the ordinary Core SpellEvent included a hostile reference added after cast start and restored Player/AI/actor state." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F54n deferred-recipient fail-closed PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# F54p verifies that ordinary Core, not a deferred Bot transaction, commits
# the real SpellEntry cooldown/GCD on the successful F54o Player cast.
f54o_line="$(grep -F '[PartyBotSimulator] F54o owning-Map preflight and ordinary-Core self-heal:' "$LOG_FILE" | tail -n 1 | sed -E 's/\\x1B\\[[0-9;]*[[:alpha:]]//g')"
for expected in "wrongGroupMemberInSnapshot=1" "wrongRecipientPreflightRejected=1" "noCoreDispatch=1" "rejectedNoEffects=1" "rejectThreatDelta=0.000" "spellReadyBefore=1" "noGcdBefore=1" "spellReadyAfterReject=1" "noGcdAfterReject=1" "selfRecipientInSnapshot=1" "selfPreflightAccepted=1" "noAdmissionCapability=1" "coreCastAccepted=1" "queuedBeforeImpact=1" "terminalMatched=1" "terminalOnce=1" "terminalInterrupted=0" "terminalSuccess=1" "terminalEngineAction=0" "terminalActionId=4115595265" "terminalEncounterId=4115595266" "terminalSpellId=19236" "terminalTargetMatchesCaster=1" "healApplied=1" "manaNonIncreasing=1" "cooldownApplicable=1" "cooldownCommitted=1" "gcdApplicable=1" "gcdCommitted=1" "currentSpellCleared=1" "eventReaped=1" "aiRestored=1" "spellListRestored=1" "cleanup=1"; do
    if [[ "$f54o_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54o ordinary-Core/preflight assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54o rejected a wrong same-Group recipient in owning-Map PartyBotAI preflight without Core dispatch, then completed an ordinary Player::CastSpell self-heal with native Core cooldown/GCD and one successful terminal; no admission capability was installed." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F54o ordinary-Core/preflight PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# F55b now uses an ordinary Core self-Heal after the caster leaves its Group.
# The passive lifecycle probe observes the real Succeeded terminal; no admission
# callback or deferred side-effect rollback is expected.
f55b_line="$(grep -F '[PartyBotSimulator] F55b ordinary-Core self-Heal after Group leave:' "$LOG_FILE" | tail -n 1 || true)"
for expected in "gate=1" "castAccepted=1" "queuedBeforeRemoval=1" "memberRemoved=1" "casterStillLive=1" "terminalOnce=1" "terminalSuccess=1" "currentSpellCleared=1" "eventReaped=1" "manaNonIncreasing=1" "gcdCommitted=1" "cooldownApplicable=" "cooldownCommitted=1" "groupRestored=1" "subgroupRestored=1" "leaderRestored=1" "assistantRestored=1" "instanceValidRestored=1" "locationRestored=1" "probeRestored=1"; do
    if [[ "$f55b_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55b ordinary-Core Group-leave assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F55b left the caster outside its original Group after Prepare and verified ordinary Core still completed the self-Heal" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F55b ordinary-Core lifecycle PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
# F57a distinguishes Bot threat-forecast policy from ordinary Core cast policy.
f57a_line="$(grep -F '[PartyBotSimulator] F57a ordinary timed Heal lifecycle:' "$LOG_FILE" | tail -n 1 || true)"
for expected in "timingProfile=1" "castTimeMs=1500" "botForecastUnknown=1" "coreCastAccepted=1" "noAdmissionCapability=1" "currentSpellObserved=1" "interruptedTerminalOnce=1" "currentSpellCleared=1" "eventReaped=1" "noImpact=1" "spellReadyBefore=1" "spellReadyAfter=1" "gcdApplicable=1" "gcdCommittedAtPrepare=1" "gcdResetOnInterrupt=1" "aiRestored=1" "spellListRestored=1" "castingTimeRestored=1"; do
    if [[ "$f57a_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F57a ordinary timed Heal assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F57a kept the cast-time Heal forecast Unknown for the Bot" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F57a ordinary Core timed-cast PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f57b_line="$(grep -F '[PartyBotSimulator] F57b ordinary Shaman LHW Core lifecycle:' "$LOG_FILE" | tail -n 1 || true)"
for expected in "shamanCreated=1" "spellbook=1" "profile=1" "castTimeMs=1500" "nonCasterTarget=1" "hostilesSeeded=1" "noAdmissionCapability=1" "castAccepted=1" "prepareObserved=1" "queuedPreparing=1" "interruptIssued=1" "interruptedTerminalOnce=1" "currentSpellCleared=1" "eventQueued=1" "eventReaped=1" "noImpact=1" "gcdCommittedAtPrepare=1" "gcdResetOnInterrupt=1" "refsRetained=1" "threatRowsCleaned=1" "otherRowsPreserved=1" "probeRestored=1" "sessionCleaned=1" "playerDetached=1" "cleanup=1"; do
    if [[ -z "$f57b_line" || "$f57b_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F57b ordinary Core lifecycle assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F57b ran Lesser Healing Wave rank 1 through ordinary Core Player CastSpell without a Core admission extension" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F57b ordinary Core cast/interrupt PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f57d_line="$(grep -F '[PartyBotSimulator] F57d all-rank Shaman LHW ordinary Core lifecycle:' "$LOG_FILE" | tail -n 1 || true)"
for expected in "shamanCreated=1" "spellbook=1" "noAdmissionCapability=1" "ranksAttempted=6" "ranksValidated=6" "castAccepted=6" "prepareObserved=6" "queuedPreparing=6" "interruptIssued=6" "interruptedTerminalOnce=6" "currentSpellCleared=6" "eventsQueued=6" "eventsReaped=6" "noImpact=6" "gcdCommittedAtPrepare=6" "gcdResetOnInterrupt=6" "referencesRetained=6" "probeRestored=6" "referenceCleanup=6" "badSpell=0" "sessionCleaned=1" "playerDetached=1" "cleanup=1"; do
    if [[ -z "$f57d_line" || "$f57d_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F57d ordinary Core lifecycle assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: all six Shaman Lesser Healing Wave ranks used ordinary Core Player CastSpell without a Core admission extension" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F57d ordinary Core cast/interrupt PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f56ak_line="$(grep -F '[PartyBotSimulator] F56ak all-rank Paladin Holy Light ordinary Core timed-cast lifecycle:' "$LOG_FILE" | tail -n 1 || true)"
for expected in "paladinCreated=1" "spellbook=1" "noAdmissionCapability=1" "ranksAttempted=9" "ranksValidated=9" "castAccepted=9" "prepareObserved=9" "queuedPreparing=9" "interruptIssued=9" "interruptedTerminalOnce=9" "currentSpellCleared=9" "eventsReaped=9" "noSideEffects=9" "gcdCommittedAtPrepare=9" "gcdResetOnInterrupt=9" "referencesRetained=9" "probeRestored=9" "referenceCleanup=9" "badSpell=0" "sessionCleaned=1" "playerDetached=1" "cleanup=1"; do
    if [[ -z "$f56ak_line" || "$f56ak_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56ak ordinary Core timed-cast assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F56ak ran all nine Holy Light ranks through ordinary Core Player CastSpell without a Core admission extension" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F56ak ordinary Core cast/interrupt PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi



# F55c requires ordinary Core impact-time Heal threat fan-out over a third
# hostile reference added after Prepare. Group/Map identity remains unchanged.
f55c_line="$(grep -F '[PartyBotSimulator] F55c ordinary-Core Heal with late hostile reference:' "$LOG_FILE" | tail -n 1 || true)"
for expected in "gate=1" "castAccepted=1" "queued=1" "lateReferenceAdded=1" "liveSetExpanded=1" "groupUnchanged=1" "terminalOnce=1" "terminalSuccess=1" "currentSpellCleared=1" "eventReaped=1" "liveThreatFanout=1" "referencesRestored=1" "probeRestored=1"; do
    if [[ "$f55c_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55c ordinary-Core live-reference assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F55c completed an ordinary Core self-Heal after a third hostile reference appeared post-Prepare" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F55c ordinary-Core threat fan-out PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# F55d mutates one raw threat value while preserving both hostile GUIDs.
# F55e separately proves the pure value comparator still accepts an unchanged
# non-empty snapshot. Neither fixture installs an admission policy.
f55d_line="$(grep -F '[PartyBotSimulator] F55d ordinary-Core Heal after raw threat drift:' "$LOG_FILE" | tail -n 1 || true)"
for expected in "gate=1" "baselineReady=1" "castAccepted=1" "queued=1" "fixtureSnapshotReady=1" "threatMutationApplied=1" "sameGuidSet=1" "snapshotChanged=1" "groupUnchanged=1" "terminalOnce=1" "terminalSuccess=1" "currentSpellCleared=1" "eventReaped=1" "liveThreatFanout=1" "referencesRestored=1" "probeRestored=1"; do
    if [[ "$f55d_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55d ordinary-Core raw-threat assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
f55e_line="$(grep -F '[PartyBotSimulator] F55e pure Heal threat-snapshot comparator:' "$LOG_FILE" | tail -n 1 || true)"
if [[ "$f55e_line" != *"stableNonEmptyGuidValueSnapshot=1"* ]] ||
   ! grep -Fq "[PartyBotSimulator] PASS: F55e accepted an unchanged non-empty GUID/value snapshot" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F55e stable-snapshot positive comparator assertion failed." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F55d completed an ordinary Core self-Heal after one existing hostile reference's raw threat value changed" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F55d ordinary-Core Heal/threat PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
# F55f validates the actual successful direct-heal threat distribution across
# every live hostile reference attached to the healed target.
f55f_line="$(grep -F '[PartyBotSimulator] F55f direct-heal threat distribution:' "$LOG_FILE" | tail -n 1 || true)"
for expected in "healApplied=1" "refCount=3" "recipientSetExact=1" "noSpellThreatBonus=1" "ownersAllowAssistThreat=1" "deltaMatches=1"; do
    if [[ "$f55f_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55f direct-heal threat-distribution assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F55f matched the real successful direct-heal assist threat delta on every hostile reference attached to the healed target" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F55f per-reference threat-distribution PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

# F56c dispatches a synthetic helpful-heal event through Core's real
# ProcDamageAndSpell path, applies root healing via DealHeal, and validates one
# triggered child heal plus both hostile threat-reference deltas.
f56c_line="$(grep -F '[PartyBotSimulator] F56c AuraScript child-heal closure:' "$LOG_FILE" | tail -n 1)"
for expected in "rootDispatch=1" "scriptAttached=1" "rootCheck=2" "attackerCheck=1" "recipientCheck=1" "childCheck=0" "onProc=1" "childCast=1" "rootHealApplied=1" "refs=2" "callbackParity=1" "threatParity=1"; do
    if [[ "$f56c_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56c AuraScript callback assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
read_f56c_metric() {
    printf '%s\n' "$f56c_line" | sed -n "s/.*$1=\\([0-9][0-9]*\\).*/\\1/p"
}
root_check="$(read_f56c_metric rootCheck)"
child_check="$(read_f56c_metric childCheck)"
root_gain="$(read_f56c_metric rootGain)"
child_gain="$(read_f56c_metric childGain)"
total_gain="$(read_f56c_metric totalGain)"
if ! [[ "$root_check" =~ ^[0-9]+$ && "$child_check" =~ ^[0-9]+$ &&
        "$root_gain" =~ ^[0-9]+$ && "$child_gain" =~ ^[0-9]+$ &&
        "$total_gain" =~ ^[0-9]+$ ]] ||
   (( root_check < 1 || child_check != 0 || root_gain <= 0 ||
      child_gain <= 0 || total_gain != root_gain + child_gain )); then
    echo "[PartyBotSimulator] F56c effective-heal/callback accounting invalid: rootCheck=$root_check childCheck=$child_check root=$root_gain child=$child_gain total=$total_gain." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F56c exercised the real AuraScript OnCheckProc attacker/recipient checks and one OnProc through Core's ProcDamageAndSpell dispatcher; the fixture applied the root heal through Core DealHeal and OnProc cast one real triggered Lesser Heal child, both effective gains and hostile ThreatManager deltas matched, and all temporary script/Aura/Map state was restored." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F56c AuraScript callback/child-heal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f56d_line="$(grep -F '[PartyBotSimulator] F56d SpellScript lifecycle:' "$LOG_FILE" | tail -n 1)"
for expected in "factory=2" "init=2" "check=2" "acceptedCheck=1" "rejectedCheck=1" "start=1" "onCast=1" "effect=1" "effect0=1" "hit=1" "afterHit=1" "finish=1" "rejectedHeal=0" "factoryAndInitParity=1" "checkParity=1" "acceptedCallbackParity=1" "rejectionParity=1" "scriptSlotRestored=1"; do
    if [[ "$f56d_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56d SpellScript assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F56d created real SpellScript instances through ScriptMgr, exercised OnInit/OnCheckCast/OnSuccessfulStart/OnCast/OnEffectExecute/OnHit/OnAfterHit/OnSuccessfulFinish on a real triggered Lesser Heal, then proved an OnCheckCast veto blocked the second spell's effects and restored the synthetic ScriptMgr slot." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F56d SpellScript factory/callback PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54q_line="$(grep -F '[PartyBotSimulator] F54q ordinary Core timed-cast interruption:' "$LOG_FILE" | tail -n 1 | sed -E 's/\\x1B\\[[0-9;]*[[:alpha:]]//g')"
for expected in "timingProfile=1" "castTimeMs=1500" "castAccepted=1" "noAdmissionCapability=1" "queuedBeforeCancel=1" "currentSpellObserved=1" "interruptApi=1" "currentSpellCleared=1" "spellFinished=1" "eventRetained=1" "terminalInterrupted=1" "terminalOnce=1" "eventReaped=1" "noEffects=1" "threatDelta=0.000" "spellReadyBefore=1" "noGcdBefore=1" "gcdCommittedAtPrepare=1" "gcdResetOnInterrupt=1" "spellReadyAfter=1" "noGcdAfter=1" "aiRestored=1" "castingTimeRestored=1"; do
    if [[ "$f54q_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54q ordinary-Core interruption assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54q used ordinary Core timed-cast interruption;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F54q ordinary-Core interruption PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54r_line="$(grep -F '[PartyBotSimulator] F54r ordinary-Core recipient drift:' "$LOG_FILE" | tail -n 1 | sed -E 's/\\x1B\\[[0-9;]*[[:alpha:]]//g')"
for expected in "timingProfile=1" "castTimeMs=1500" "castAccepted=1" "noAdmissionCapability=1" "queuedBeforeMutation=1" "selectorChanged=1" "inputTargetChanged=1" "noHealBeforeImpact=1" "terminalSucceeded=1" "terminalInterrupted=0" "terminalOnce=1" "currentSpellCleared=1" "eventReaped=1" "manaNonIncreasing=1" "gcdCommittedAtPrepare=1" "selectorRestored=1" "castingTimeRestored=1" "aiRestored=1"; do
    if [[ "$f54r_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54r ordinary-Core recipient assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
f54r_tank_gain="$(printf '%s\n' "$f54r_line" | sed -nE 's/.*tankHealGain=([0-9]+).*/\1/p')"
if [[ ! "$f54r_tank_gain" =~ ^[0-9]+$ ]] || (( f54r_tank_gain <= 0 )); then
    echo "[PartyBotSimulator] F54r did not report a positive Core-applied heal to the re-resolved Group recipient." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F54r used an ordinary Core timed cast with no admission adapter;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F54r ordinary-Core recipient PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54s_line="$(grep -F '[PartyBotSimulator] F54s ordinary-Core removed Group recipient:' "$LOG_FILE" | tail -n 1 | sed -E 's/\\x1B\\[[0-9;]*[[:alpha:]]//g')"
for expected in "gatePassed=1" "timingProfile=1" "castTimeMs=1500" "castAccepted=1" "noAdmissionCapability=1" "queuedBeforeRemoval=1" "selectorChanged=1" "inputTargetChanged=1" "memberRemoved=1" "recipientStillLive=1" "terminalSucceeded=1" "terminalInterrupted=0" "terminalOnce=1" "targetResults=0" "currentSpellCleared=1" "eventReaped=1" "manaMatchesCoreCost=1" "noGroupHealing=1" "spellReadyBefore=1" "gcdCommittedAtPrepare=1" "cooldownCommitted=1" "selectorRestored=1" "castingTimeRestored=1" "memberRestored=1" "subgroupRestored=1" "instanceValidRestored=1" "locationRestored=1" "leaderRestored=1" "assistantRestored=1" "probeRestored=1"; do
    if [[ "$f54s_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54s ordinary-Core removed-recipient assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
f54s_threat_delta="$(printf '%s\n' "$f54s_line" | sed -nE 's/.*threatDelta=([-0-9.]+).*/\1/p')"
if [[ "$f54s_threat_delta" != "0.000" ]]; then
    echo "[PartyBotSimulator] F54s ordinary-Core empty target set changed healer/recipient threat: $f54s_threat_delta." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F54s used an ordinary Core timed cast after Group::RemoveMember(GROUP_LEAVE);" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F54s ordinary-Core empty-recipient PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi


f56an_line="$(grep -F '[PartyBotSimulator] F56an owning-Map Priest Bot direct-Heal preflight:' "$LOG_FILE" | tail -n 1 | sed -E 's/\\x1B\\[[0-9;]*[[:alpha:]]//g')"
for expected in "isolatedWorldMap=1" "groupReady=1" "hostileReferenceReady=1" "botAIReady=1" "preflightAIInstalled=1" "snapshotReady=1" "sameGroupRecipientInSnapshot=1" "groupPreflightAccepted=1" "outsiderAbsentFromSnapshot=1" "outsiderPreflightRejected=1" "castTimeEstimateUnknown=1" "noCoreDispatch=1" "preflightAIRestored=1" "referenceCleanup=1" "groupCleaned=1" "groupUnregistered=1" "sessionsCleaned=1" "playersDetached=1" "actorsCleaned=1" "mapDeleted=1" "cleanup=1"; do
    if [[ "$f56an_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56an Bot preflight assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: owning-Map Priest PartyBotAI accepted an injured same-Group member and rejected an injured same-faction outsider before Core dispatch;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F56an Bot preflight PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f56ao_line="$(grep -F '[PartyBotSimulator] F56ao same-Group member Holy Light impact/threat:' "$LOG_FILE" | tail -n 1 | sed -E 's/\\x1B\\[[0-9;]*[[:alpha:]]//g')"
for expected in "groupMembers=2" "sameGroupAtImpact=1" "noAdmissionAdapter=1" "hostilesCreated=1" "recipientReferences=3" "referencesExact=1" "casterDecoyReferenceExact=1" "castAccepted=1" "queuedCastTime=2500" "queuedTimer=2500" "queuedTarget=1" "queuedPreparing=1" "noHealBeforeImpact=1" "impactCompleted=1" "actualHeal=1" "manaSpent=1" "spellEventReaped=1" "noSpellThreatBonus=1" "threatDeltasMatch=1" "recipientThreatStable=1" "decoyThreatIsolated=1" "hostileRefsCleaned=1" "actorsCleaned=1" "cleanup=1"; do
    if [[ "$f56ao_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56ao Group-member impact assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: an ordinary Paladin Player completed a real Holy Light cast on a live same-Group member;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F56ao Group-member impact PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54t_line="$(grep -F '[PartyBotSimulator] F54t ordinary-Core detached Group recipient:' "$LOG_FILE" | tail -n 1 | sed -E 's/\\x1B\\[[0-9;]*[[:alpha:]]//g')"
for expected in "castAccepted=1" "noAdmissionCapability=1" "queuedBeforeRemoval=1" "selectorChanged=1" "inputTargetChanged=1" "mapRemoved=1" "groupPreserved=1" "queuedGuidRetained=1" "nativeTerminalObserved=1" "terminalMatched=1" "terminalOnce=1" "terminalInterrupted=1" "terminalSuccess=0" "terminalEngineAction=0" "terminalActionId=4115595273" "terminalEncounterId=4115595274" "terminalSpellId=19236" "terminalTargetMatchesCaster=1" "currentSpellCleared=1" "eventReaped=1" "noEffects=1" "threatDelta=0.000" "spellReadyBefore=1" "noGcdBefore=1" "gcdApplicable=1" "gcdCommittedAtPrepare=1" "gcdResetOnCancel=1" "spellReadyAfter=1" "noGcdAfter=1" "selectorRestored=1" "mapRestored=1" "worldRestored=1" "locationRestored=1" "groupRestored=1" "subgroupRestored=1" "instanceValidRestored=1" "leaderRestored=1" "assistantRestored=1" "probeRestored=1"; do
    if [[ "$f54t_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54t ordinary-Core detached-recipient assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
f54t_expected_guid="$(printf '%s\n' "$f54t_line" | sed -nE 's/.*expectedTargetGuid=([0-9]+).*/\1/p')"
if [[ -z "$f54t_expected_guid" ]]; then
    echo "[PartyBotSimulator] F54t expected detached recipient GUID was not reported." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F54t used an ordinary Core cast with no admission adapter;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F54t ordinary-Core detached-recipient PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54u_line="$(grep -F '[PartyBotSimulator] F54u cross-Map Group recipient:' "$LOG_FILE" | tail -n 1 || true)"
for expected in "gatePassed=1" "castAccepted=1" "noAdmissionCapability=1" "queuedBeforeTransfer=1" "selectorChanged=1" "inputTargetChanged=1" "sourceRemoved=1" "groupPreserved=1" "destinationAdded=1" "liveOnDestination=1" "sourceCannotResolve=1" "queuedGuidRetained=1" "nativeTerminalObserved=1" "terminalMatched=1" "terminalOnce=1" "terminalCalls=1" "nativeFailed=1" "terminalSuccess=0" "terminalInterrupted=0" "terminalEngineAction=0" "terminalActionId=4115595275" "terminalEncounterId=4115595276" "terminalSpellId=19236" "terminalTargetMatchesCaster=1" "currentSpellCleared=1" "eventReaped=1" "probeIntactBeforeUpdate=1" "probeIntactAfterUpdate=1" "noEffects=1" "threatDelta=0.000" "spellReadyBefore=1" "noGcdBefore=1" "gcdApplicable=1" "gcdCommittedAtPrepare=1" "gcdRetainedAfterFailure=1" "spellReadyAfter=1" "noGcdAfter=0" "selectorRestored=1" "destinationRemoved=1" "mapRestored=1" "worldRestored=1" "locationRestored=1" "groupRestored=1" "subgroupRestored=1" "instanceValidRestored=1" "leaderRestored=1" "assistantRestored=1" "destinationBindReleased=1" "destinationMapDeleted=1" "probeRestored=1"; do
    if [[ "$f54u_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54u ordinary-Core cross-Map assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
f54u_expected_guid="$(printf '%s\n' "$f54u_line" | sed -nE 's/.*expectedTargetGuid=([0-9]+).*/\1/p')"
if [[ -z "$f54u_expected_guid" ]]; then
    echo "[PartyBotSimulator] F54u expected cross-Map recipient GUID was not reported." | tee -a "$LOG_FILE"
    exit 1
fi
if [[ "$f54u_expected_guid" == "$f54t_expected_guid" ]]; then
    echo "[PartyBotSimulator] F54u must use a different live Group recipient from F54t." | tee -a "$LOG_FILE"
    exit 1
fi
if grep -F "[PartyBotSpellAdmission] cast CheckCast(false) rejected: spell=19236" "$LOG_FILE" | grep -F "target=$f54u_expected_guid" | grep -F 'skipCheck=0 state=1' >/dev/null; then
    echo "[PartyBotSimulator] F54u unexpectedly used the retired deferred-admission rejection path." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F54u used ordinary Core cast without admission capability;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] F54u ordinary-Core cross-Map PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if [[ "$f54u_line" != *"locationRestored=1"* ]]; then
    echo "[PartyBotSimulator] F54u did not restore the queued recipient's exact source location." | tee -a "$LOG_FILE"
    exit 1
fi
f67a_line="$(grep -F '[PartyBotSimulator] Group/Raid Phase 2c cross-Map partition lifecycle:' "$LOG_FILE" | tail -n 1 || true)"
if [[ -z "$f67a_line" ]]; then
    echo "[PartyBotSimulator] The Phase 2c cross-Map partition lifecycle summary was not found." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in "rosterPublished=1" "sourceBeforeComplete=1" "twoMapPartitions=1" "sourceCompleteAfterTransfer=1" "destinationCompleteAfterTransfer=1" "movedMemberOnDestination=1" "expiryTriggered=1" "expiredUnknown=1" "freshAfterExpiry=1" "oldDestinationRetired=1" "mapRecreated=1" "recreatedPartitionCaptured=1" "memberRestored=1" "recreatedMapRetired=1" "positionRestored=1" "cleanup=1"; do
    if [[ "$f67a_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F67a cross-Map lifecycle assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F67a exercised real cross-Map Group observation partitions, verified source/destination ownership after transfer, expired both live cursors to Unknown, observed fresh epoch continuation, retired the destroyed destination Map, recreated a new instance/lifetime for the same map ID, captured the moved member again, restored its exact source position and all actor/binding state." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The dedicated Phase 2c cross-Map lifecycle PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f54m_guard_count="$(grep -Fc 'Spell 2061 triggered by aura spell 14892 too deep in cast chain for cast.' "$LOG_FILE" || true)"
if [[ "$f54m_guard_count" != "5" ]]; then
    echo "[PartyBotSimulator] Expected exactly five Core cast-chain guard rejections for the cyclic Flash Heal child, found $f54m_guard_count." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F54m executed a four-cast nested target-trigger chain for all five Players, matched each hostile ThreatManager, and restored Core's cast-chain limit after rejecting the fifth cyclic dispatch." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54m bounded child-chain/loop-protection PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F54e a real Core helpful-heal recipient aura with TAKE_HELPFUL_SPELL proc flags makes the direct-heal threat estimate fail closed; aura removal restores the clean recipient state and the temporary proc flags are restored." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54e recipient-side helpful-proc PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F54f executed real Core PROC_TRIGGER_SPELL child heals from both caster-side and recipient-side helpful proc flags; measured effective child healing and exact per-hostile healer/tank threat deltas, and restored the temporary aura spell row." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54f real triggered-child proc PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f54f_line="$(grep -F '[PartyBotSimulator] F54f triggered child heal:' "$LOG_FILE" | tail -n 1)"
for expected in "rowReady=1" "procEventPresent=1" "procEventRestored=1" "casterAura=1" "casterVeto=1" "casterProcFlush=1" "casterThreat=1" "recipientAura=1" "recipientVeto=1" "recipientProcFlush=1" "recipientThreat=1" "rowRestored=1"; do
    if ! printf '%s\n' "$f54f_line" | grep -F "$expected" >/dev/null; then
        echo "[PartyBotSimulator] F54f triggered-child assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

# These fields are measured effective-health deltas, not boolean flags. Match
# the fixture's own childObserved contract: a positive root heal, more than ten
# points of actual child healing, and an exact root + child = total accounting.
read_f54f_metric() {
    printf '%s\n' "$f54f_line" | sed -n "s/.*$1=\\([0-9][0-9]*\\).*/\\1/p"
}
for side in caster recipient; do
    control="$(read_f54f_metric "${side}Control")"
    root="$(read_f54f_metric "${side}Root")"
    total="$(read_f54f_metric "${side}Total")"
    child="$(read_f54f_metric "${side}Child")"
    if ! [[ "$control" =~ ^[0-9]+$ && "$root" =~ ^[0-9]+$ && "$total" =~ ^[0-9]+$ && "$child" =~ ^[0-9]+$ ]] ||
       (( control <= 0 || root <= 0 || child <= 10 || total != root + child )); then
        echo "[PartyBotSimulator] F54f ${side}-side effective-heal accounting invalid: control=${control:-missing} root=${root:-missing} child=${child:-missing} total=${total:-missing}." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54g real Core SPELL_AURA_ADD_TARGET_TRIGGER dispatched one child heal for each successful target of a five-Player Prayer of Healing; every recipient's live HostileRefManager fan-out matched both hostile ThreatManager deltas, and temporary spell fields plus Group health were restored." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54g real target-trigger fan-out PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f54g_line="$(grep -F '[PartyBotSimulator] F54g target-trigger fan-out:' "$LOG_FILE" | tail -n 1)"
for expected in "rowReady=1" "refsValid=1" "baselineCast=1" "rootTargets=5" "auraAttached=1" "triggeredCast=1" "childTargets=5" "threatMatched=1" "auraRemoved=1" "auraRowRestored=1" "rootRowRestored=1" "childRowRestored=1"; do
    if [[ "$f54g_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54g target-trigger assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F54g skipped a Core-immune selected Group recipient in target-trigger fan-out; only the four successful Prayer of Healing targets received child heals, and both hostile ThreatManagers matched the successful recipients' effective-healing projections." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54g unsuccessful-target skip PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f54g_immune_line="$(grep -F '[PartyBotSimulator] F54g unsuccessful-target guard:' "$LOG_FILE" | tail -n 1)"
for expected in "rowReady=1" "castAccepted=1" "rootTargets=4" "childTargets=4" "immuneTargetUnhealed=1" "threatMatched=1" "auraRemoved=1" "immunityCleared=1" "spellRowsRestored=1"; do
    if [[ "$f54g_immune_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54g unsuccessful-target assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F54g redirected SPELL_AURA_ADD_TARGET_TRIGGER child healing to the caster after Core successfully reflected the hostile root spell; the reflecting Creature remained untouched and both hostile ThreatManagers matched the caster's effective child heal." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54g reflect-to-caster fan-out PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f54g_reflect_line="$(grep -F '[PartyBotSimulator] F54g reflect-to-caster fan-out:' "$LOG_FILE" | tail -n 1)"
for expected in "rowReady=1" "reflectAuraAttached=1" "reflectAuraActive=1" "controlHitCaster=1" "casterAuraAttached=1" "triggeredCast=1" "targetUntouched=1" "threatMatched=1" "reflectAuraRemoved=1" "casterAuraRemoved=1" "spellRowsRestored=1"; do
    if [[ "$f54g_reflect_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54g reflect-to-caster assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F54g skipped a target removed after the delayed projectile captured its GUID; the live-target control triggered a caster self-heal, while the removed-target projectile produced no child self-heal or healing-assist threat." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54g deleted-target skip PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f54g_deleted_line="$(grep -F '[PartyBotSimulator] F54g deleted-target guard:' "$LOG_FILE" | tail -n 1)"
for expected in "rowReady=1" "auraAttached=1" "alwaysHitApplied=1" "controlCast=1" "controlPending=1" "controlRootHit=1" "deletedCast=1" "projectilePending=1" "targetRemoved=1" "targetGuidUnresolved=1" "casterUnhealed=1" "remainingThreatUnchanged=1" "auraRemoved=1" "spellRowsRestored=1"; do
    if [[ "$f54g_deleted_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54g deleted-target assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F54h real Core SPELL_AURA_ADD_TARGET_TRIGGER recursively dispatched child and grandchild heals for all five targets; measured root/child/grandchild effective healing and matched both hostile ThreatManagers." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F54h nested target-trigger PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f54h_line="$(grep -F '[PartyBotSimulator] F54h nested target-trigger chain:' "$LOG_FILE" | tail -n 1)"
for expected in "rowReady=1" "rootCast=1" "rootTargets=5" "stage2AuraAttached=1" "stage2Cast=1" "childTargets=5" "stage2AuraRemoved=1" "stage3AuraAttached=1" "stage3Cast=1" "grandchildTargets=5" "threatMatched=1" "stage3AuraRemoved=1" "auraRowsRestored=1" "rootRowRestored=1" "childRowRestored=1" "grandchildRowRestored=1"; do
    if [[ "$f54h_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54h nested target-trigger assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

f54e_recipient_line="$(grep -F '[PartyBotSimulator] F54e recipient-side helpful proc:' "$LOG_FILE" | tail -n 1)"
for expected in "auraAttached=1" "procVeto=1" "impactsEmpty=1" "auraRemoved=1" "procFlagsRestored=1"; do
    if ! printf '%s\n' "$f54e_recipient_line" | grep -F "$expected" >/dev/null; then
        echo "[PartyBotSimulator] F54e recipient-side proc assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F53f a real successful Core Priest Spell terminal released every matching threat fan-out row and preserved another action by the same Bot, another Bot's row, and a stale cross-encounter event." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F53f successful Core threat-reservation terminal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f53f_success_state_line="$(grep -F '[PartyBotSimulator] F53f real Core successful terminal reservation:' "$LOG_FILE" | tail -n 1)"
for expected in "listener=1" "rowsSeeded=1" "matchingActionRowsReleased=1" "sameBotOtherActionPreserved=1" "otherBotActionPreserved=1" "staleEncounterIgnored=1"; do
    if [[ "$f53f_success_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F53f successful-terminal assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F53f real Core Interrupted and Failed Spell terminals released every in-flight threat row owned by the matching Bot/action while preserving another action by the same Bot and unrelated rows owned by another Bot." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F53f interrupted/failed Core threat-reservation terminal PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f53f_failure_state_line="$(grep -F '[PartyBotSimulator] F53f real Core terminal reservation matrix:' "$LOG_FILE" | tail -n 1)"
for expected in "listener=1" "interruptedSeeded=1" "interruptedRowsReleased=1" "interruptedUnrelatedPreserved=1" "interruptedNoEncounterTerminal=1" "failedSeeded=1" "failedRowReleased=1" "failedUnrelatedPreserved=1" "failedNoEncounterTerminal=1"; do
    if [[ "$f53f_failure_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F53f interrupted/failed-terminal assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: the real five-Player Group PartySnapshotBuilder copied a ROLE_HEALER Priest's learned Lesser Heal ranks 2050/2052 with Core-calculated mana costs, sorted unique spell ranks and deterministic affordable rank selection." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F53a real Priest spell snapshot PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: real five-Player Group PartySnapshotBuilder copied the opaque Core movement request identity and point ID, retained legacy point IDs without an owned request, and left idle member request identity empty." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The generic Core point-movement request-token PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

movement_snapshot_line="$(grep -F '[PartyBotSimulator] Group PartySnapshotBuilder point movement:' "$LOG_FILE" | tail -n 1)"
for expected in "group=1" "requestStarted=1" "requestCopied=1" "legacyStarted=1" "legacyUnowned=1" "idleEmpty=1" "engineRestored=1" "legacyRestored=1" "idleUnchanged=1"; do
    if [[ "$movement_snapshot_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] Generic point-movement snapshot assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: StopPointMovementAction rejected a stale A snapshot while stacked Engine move B remained current, observed B then A Interrupted terminals in Core expiry order, ignored a legacy point generator, and cancelled exact Engine move C with its matching Interrupted terminal." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The StopPointMovementAction Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: MovePointAction used only GUID/value commands, rejected out-of-bounds destinations, preserved the exact unrelated movement generator, and treated its matching typed Reached terminal—not request acceptance—as proof of arrival." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The MovePointAction Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: StopAutoAttackAction used the snapshot victim GUID and live Core AttackStop, preserved selection/combat and unchanged health/threat, and rejected a different live victim without calling CombatStop." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The StopAutoAttackAction Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: FaceTargetAction used snapshot geometry to face a live selected hostile, skipped an already-facing target, and rejected stale-friendly and moving actors without disturbing position, movement or combat state." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The FaceTargetAction Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: ClearStaleTargetAction cleared a missing selection during a live encounter while preserving a different victim, melee state, attacker reference, combat flag and ThreatManager values." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The ClearStaleTargetAction Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: FollowPartyMemberAction used a GUID-only current-follow snapshot to avoid restarting the same target, retargeted the native Player FollowMovementGenerator to a new group member, and rejected stale live-Group membership without disturbing movement." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The FollowPartyMemberAction Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F52a reapplied the native FollowMovementGenerator when the same live Group leader required a different stable formation slot and verified the new Core offset/angle." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52a same-target formation-update Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F52b retargeted an existing Bot follower after Group::ChangeLeader handed leadership to another live member, then restored the original owner as Group Leader when the Bot itself was promoted and followed the restored leader through NewEngine with zero Legacy policy entry/dispatch." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52b Group-leader handoff/owner restoration Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F52d removed and re-added a real PartyBot Player through Group::RemoveMember/AddMember; the shared production snapshot released only its slot, preserved the other three assignments, and the returning Bot reclaimed the vacant slot and resumed native Follow through NewEngine with zero Legacy policy entry/dispatch." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52d production Group departure/rejoin Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F52f closed a real five-Player Group encounter immediately on a full wipe, preserved it through a single Bot death, cleared encounter reservations once, verified Core death cleanup and Dead-state observation, then resurrected all members and restored four unique native NewEngine Follow offsets without restarting combat or entering Legacy policy." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52f five-Player wipe/resurrection recovery Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52f_state_line="$(grep -F '[PartyBotSimulator] F52f five-Player wipe recovery:' "$LOG_FILE" | tail -n 1)"
for expected in encounterStarted=1 reservationsSeeded=1 partialDeathSafe=1 wipeClosed=1 reservationsCleared=1 repeatedWipeIdempotent=1 followStoppedOnDeath=1 deadStateObserved=1 resurrectionRecovered=1 noFalseEncounterRestart=1; do
    if [[ "$f52f_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52f wipe/recovery state assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
party_wipe_end_count="$(grep -Ec '\[PartyBotEngineTrace\].*event=encounter_end .*reason=party_wipe([^[:alnum:]_]|$)' "$LOG_FILE" || true)"
if [[ "$party_wipe_end_count" != "1" ]]; then
    echo "[PartyBotSimulator] Expected exactly one Core encounter_end terminal with reason=party_wipe, found $party_wipe_end_count." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F52g Core created a real resurrectable corpse and released ghost; NewEngine selected its self-resurrection action, Core Player::ResurrectPlayer restored the Bot and converted the corpse to bones, then NewEngine restored the original formation Follow without Legacy policy entry/dispatch." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g NewEngine ghost self-resurrection Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_state_line="$(grep -F '[PartyBotSimulator] F52g NewEngine ghost self-resurrection:' "$LOG_FILE" | tail -n 1)"
for expected in corpseCreated=1 ghostReleased=1 actionCandidate=1 selfResurrected=1 corpseConvertedToBones=1 followRestored=1 newEngineOnly=1; do
    if [[ "$f52g_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52g ghost self-resurrection assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F52g-B NewEngine selected a same-Group corpse, Core Spell::finish created one resurrection offer and emitted the matching Engine action terminal, and the exact reservation was released; live released-ghost, departed-member and out-of-range snapshots were rejected before casting." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g-B group-resurrection Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_b_state_line="$(grep -F '[PartyBotSimulator] F52g-B group resurrection:' "$LOG_FILE" | tail -n 1)"
for expected in spellAvailable=1 ghostRejected=1 foreignGroupRejected=1 outOfRangeRejected=1 selected=1 castStarted=1 requestPending=1 terminalMatched=1 reservationReleased=1 targetAccepted=1 newEngineOnly=1; do
    if [[ "$f52g_b_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52g-B group-resurrection assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F52g-C1 interrupted a real Core resurrection cast;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g-C1 interrupted group-resurrection Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_c1_state_line="$(grep -F '[PartyBotSimulator] F52g-C1 interrupted group resurrection:' "$LOG_FILE" | tail -n 1)"
for expected in listener=1 selected=1 castStarted=1 interruptedTerminal=1 reservationReleased=1 noOffer=1 unrelatedReservationPreserved=1; do
    if [[ "$f52g_c1_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52g-C1 interruption assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F52g-C2 depleted mana after a real Core resurrection cast began;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g-C2 failed group-resurrection Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_c2_state_line="$(grep -F '[PartyBotSimulator] F52g-C2 failed group resurrection:' "$LOG_FILE" | tail -n 1)"
for expected in listener=1 selected=1 castStarted=1 failedTerminal=1 reservationReleased=1 noOffer=1; do
    if [[ "$f52g_c2_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52g-C2 failure assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F52g-C3 expired a pending real Core resurrection reservation before its late Interrupted terminal;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g-C3 reservation-expiry/late-terminal Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_c3_state_line="$(grep -F '[PartyBotSimulator] F52g-C3 expired pending group resurrection:' "$LOG_FILE" | tail -n 1)"
for expected in listener=1 selected=1 castStarted=1 reservationExpired=1 reservationReclaimed=1 lateInterruptedTerminal=1 successorPreserved=1 noOffer=1; do
    if [[ "$f52g_c3_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52g-C3 expiry-race assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F52g-C4 target Player::BuildPlayerRepop interrupted a real incoming Core resurrection cast," "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g-C4 target spirit-release Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_c4_state_line="$(grep -F '[PartyBotSimulator] F52g-C4 target released spirit during group resurrection:' "$LOG_FILE" | tail -n 1)"
for expected in listener=1 selected=1 castStarted=1 reservationCreated=1 targetReleased=1 interruptedTerminal=1 reservationReleased=1 noOffer=1; do
    if [[ "$f52g_c4_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52g-C4 target-release assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F52g-C5 Core interrupted the dead resurrection caster's pending spell and PartyBotAI::OnAliveStateChanged released all owner rows, including its Heal reservation, while preserving another Bot's same-target Heal reservation." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g-C5 owner-death cleanup Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_c5_state_line="$(grep -F '[PartyBotSimulator] F52g-C5 resurrection caster died during group resurrection:' "$LOG_FILE" | tail -n 1)"
for expected in listener=1 selected=1 castStarted=1 auxiliaryReservation=1 unrelatedReservation=1 healReservations=1 ownerDied=1 interruptedTerminal=1 ownerRowsReleased=1 ownerHealReleased=1 targetHealReservation=1 targetHealReleased=1 unrelatedTargetHealPreserved=1 unrelatedPreserved=1 otherHealPreserved=1 noOffer=1; do
    if [[ "$f52g_c5_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52g-C5 owner-death assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F52g-C6 Core interrupted the departing Bot's pending resurrection cast before source Map::Remove; PartyBotAI::OnMapLeave released the owner's Heal row while preserving another Bot's same-target Heal reservation, and the Player was restored to the source Map." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g-C6 owner map-leave Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_c6_state_line="$(grep -F '[PartyBotSimulator] F52g-C6 resurrection caster left source Map during group resurrection:' "$LOG_FILE" | tail -n 1)"
for expected in listener=1 selected=1 castStarted=1 auxiliaryReservation=1 unrelatedReservation=1 healReservations=1 interruptedTerminal=1 auxiliaryPreservedUntilLeave=1 mapLeaveProcessed=1 ownerRowsReleased=1 ownerHealReleased=1 unrelatedPreserved=1 otherHealPreserved=1 playerRestored=1 coordinatorReacquired=1 noOffer=1; do
    if [[ "$f52g_c6_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52g-C6 owner-map-leave assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F55k real Core OnAliveStateChanged cleared HealReservations targeting the dead Bot across owners while preserving another healer's reservation for a different target." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F55k HealReservation target-death Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f55k_state_line="$(grep -F '[PartyBotSimulator] F55k HealReservation target-death lifecycle:' "$LOG_FILE" | tail -n 1)"
for expected in targetHealReservation=1 targetHealReleased=1 unrelatedTargetHealPreserved=1; do
    if [[ "$f55k_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55k target-death assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F55h proved that Core death and source-Map departure release only the departing Bot's HealReservation while preserving another Bot's additive reservation for the same target." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F55h HealReservation owner-lifecycle Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f55h_state_line="$(grep -F '[PartyBotSimulator] F55h HealReservation owner lifecycle:' "$LOG_FILE" | tail -n 1)"
for expected in deathRowsSeeded=1 deathOwnerReleased=1 deathOtherPreserved=1 mapLeaveRowsSeeded=1 mapLeaveOwnerReleased=1 mapLeaveOtherPreserved=1; do
    if [[ "$f55h_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55h owner-lifecycle assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F52g-C8 transferred the resurrection caster through real Core Map::Remove/Map::Add into a distinct dungeon instance;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g-C8 owner map-transfer Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_c8_state_line="$(grep -F '[PartyBotSimulator] F52g-C8 resurrection caster transferred to another Map during group resurrection:' "$LOG_FILE" | tail -n 1)"
for expected in listener=1 selected=1 castStarted=1 destinationMapCreated=1 auxiliaryReservation=1 unrelatedReservation=1 interruptedTerminal=1 auxiliaryPreservedUntilMapLeave=1 mapLeaveProcessed=1 ownerRowsReleased=1 unrelatedPreserved=1 oldShardPreserved=1 destinationEntered=1 destinationCoordinator=1 destinationSnapshot=1 returnedToSource=1 sourceCoordinatorReacquired=1 destinationMapCleaned=1 noOffer=1 newEngineOnly=1; do
    if [[ "$f52g_c8_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52g-C8 owner map-transfer assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F52g-C7 Core Spell::update re-resolved the departed corpse GUID," "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g-C7 target map-departure Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_c7_state_line="$(grep -F '[PartyBotSimulator] F52g-C7 resurrection target left source Map during group resurrection:' "$LOG_FILE" | tail -n 1)"
for expected in listener=1 selected=1 castStarted=1 auxiliaryReservation=1 unrelatedReservation=1 targetCoordinatorShared=1 healReservations=1 targetRemoved=1 targetHealRowsReleased=1 unrelatedHealPreserved=1 interruptedTerminal=1 resurrectionReservationReleased=1 auxiliaryPreserved=1 unrelatedPreserved=1 targetRestored=1 targetCoordinatorReacquired=1 noOffer=1; do
    if [[ "$f52g_c7_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F52g-C7 target-map-departure assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F55j real Core Map::Remove reached the departing target Bot's PartyBotAI::OnMapLeave, cleared additive HealReservations for that target across owners, and preserved the same healer's reservation for another target." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F55j HealReservation target-removal Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f55j_state_line="$(grep -F '[PartyBotSimulator] F55j HealReservation target-removal lifecycle:' "$LOG_FILE" | tail -n 1)"
for expected in targetCoordinatorShared=1 rowsSeeded=1 targetRowsReleased=1 unrelatedOwnerTargetRowPreserved=1; do
    if [[ "$f55j_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55j target-removal assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: F55r real Core Group::Disband removed every member; the next owning-Map NewEngine update for each Bot closed the shared encounter, cleared every cross-owner HealReservation, and released all four shard references." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F55r Group::Disband HealReservation cleanup Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f55r_state_line="$(grep -F '[PartyBotSimulator] F55r real Group::Disband HealReservation lifecycle:' "$LOG_FILE" | tail -n 1)"
for expected in sourceReady=1 botCoordinatorsReacquired=1 coordinatorShared=1 encounterActiveBefore=1 rowsSeeded=1 rowsPresentBefore=1 disbanded=1 allMembersUngrouped=1 allBotsObservedNoGroup=1 allBotCoordinatorsReleased=1 encounterClosed=1 allHealRowsCleared=1 noActionRowsRetained=1 cleanup=1; do
    if [[ "$f55r_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55r Group::Disband cleanup assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done


f55t_state_line="$(grep -F '[PartyBotSimulator] F55t same-Map human Group target binding rebind:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f55t_state_line" ]]; then
    echo "[PartyBotSimulator] F55t same-Map human Group target binding-rebind summary missing." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in \
    "fixtureReady=1" "rowsSeeded=1" "snapshotBefore=1" "noPartyBotAI=1" \
    "mapRemove=1" "bindingInvalidated=1" "targetRowsReleasedBeforeReadd=1" \
    "unrelatedTargetPreserved=1" "mapAdd=1" "bindingAdvanced=1" \
    "groupPreserved=1" "snapshotRebuilt=1" "staleRowsAbsentAfterRebind=1" \
    "cleanup=1"; do
    if [[ "$f55t_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55t same-Map binding-rebind assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F55t removed a human Group target from its source Map and re-added the same GUID before any Map update or roster reconciliation; Map::Remove synchronously retired both owners' HealReservations, preserved unrelated target work, and the fresh binding/snapshot did not inherit stale coverage." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F55t same-Map binding-rebind Core PASS marker missing." | tee -a "$LOG_FILE"
    exit 1
fi

f55s_state_line="$(grep -F '[PartyBotSimulator] F55s cross-Map human Group target HealReservation cleanup:' "$LOG_FILE" | tail -n 1)"
for expected in destinationMapCreated=1 rowsSeeded=1 snapshotBefore=1 sourceRemove=1 bindingInvalidated=1 destinationAdd=1 destinationBindingIssued=1 groupSlotPreserved=1 sourceRosterRebuilt=1 targetRowsReleased=1 unrelatedTargetPreserved=1 returnedToSource=1 sourceBindingReissued=1 groupRestored=1 destinationMapCleaned=1 cleanup=1; do
    if [[ "$f55s_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55s cross-Map human Group target assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F55s transferred a human Group member through real Core Map::Remove/Map::Add into a distinct dungeon Map without removing the Group slot; source-Map roster reconciliation released both owners' HealReservations for that target, preserved an unrelated target reservation, and restored the member and temporary Map cleanly." "$LOG_FILE" >/dev/null


f55u_state_line="$(grep -F '[PartyBotSimulator] F55u DungeonMap unload retires shard HealReservations:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f55u_state_line" ]]; then
    echo "[PartyBotSimulator] F55u DungeonMap unload lifecycle summary missing." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in \
    "mapCreated=1" "playersCreated=1" "groupCreated=1" "groupRegistered=1" \
    "groupUnregistered=1" "membersAdded=1" "aisInstalled=1" \
    "reservationsSeeded=1" "unloadCalled=1" "mapRefsDetached=1" \
    "humanPendingTeleport=1" "humanRemoved=1" "targetRowsReleased=1" \
    "externalOwnerTargetRowReleased=1" "ownerOrderVerified=1" \
    "foreignRowPreservedAfterHumanLeave=1" "ownerTeleportsCompleted=1" \
    "ownerRowsReleased=1" "foreignRowPreservedAfterOwnersLeave=1" \
    "ownerAIsDetached=1" "groupSlotsPreserved=1" "sessionsCleaned=1" \
    "groupCleaned=1" "mapDeleted=1" "registryRetired=1" "cleanup=1"; do
    if [[ "$f55u_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55u DungeonMap unload assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: DungeonMap::UnloadAll retired the human target's cross-owner HealReservations through real delayed Core homebind removal, then retired each Bot owner's rows through PartyBotAI::OnMapLeave while preserving an unrelated foreign reservation; sessions, Group and temporary dungeon Map were cleanly retired." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F55u DungeonMap unload Core PASS marker missing." | tee -a "$LOG_FILE"
    exit 1
fi

f55v_state_line="$(grep -F '[PartyBotSimulator] F55v real WorldSession Bot-owner logout lifecycle:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f55v_state_line" ]]; then
    echo "[PartyBotSimulator] F55v real WorldSession logout lifecycle summary missing." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in \
    "mapReady=1" "playersReady=1" "groupReady=1" "groupRegistered=1" \
    "membersAdded=1" "aisInstalled=1" "coordinatorShared=1" "encounterStarted=1" \
    "reservationsSeeded=1" "firstLogoutCompleted=1" "leaverOwnerRowsReleased=1" \
    "leaverTargetRowsReleased=1" "peerReservationPreserved=1" \
    "peerBotRemained=1" "encounterPreserved=1" "groupSlotsPreserved=1" \
    "peerCoordinatorPreserved=1" "lastLogoutCompleted=1" \
    "lastBotClosedEncounter=1" "allReservationsReleased=1" \
    "humanLogoutCompleted=1" "sessionsCleaned=1" "mapActorsGone=1" \
    "groupCleaned=1" "groupUnregistered=1" "registryRetired=1" "mapDeleted=1" "cleanup=1"; do
    if [[ "$f55v_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F55v WorldSession logout assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: real WorldSession::LogoutPlayer(false) retired only the departing Bot owner's HealReservations and target rows, preserved the peer Bot's additive Heal slot and active Group-shard encounter, then the last Bot logout closed the encounter and all sessions, Group and registry state were cleaned." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F55v WorldSession logout Core PASS marker missing." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F52g-C lifecycle checks retained exclusive NewEngine authority without Legacy policy entry or dispatch." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F52g-C exclusive NewEngine authority PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
f52g_c_authority_state_line="$(grep -F '[PartyBotSimulator] F52g-C NewEngine authority:' "$LOG_FILE" | tail -n 1)"
if [[ "$f52g_c_authority_state_line" != *"valid=1"* ]]; then
    echo "[PartyBotSimulator] F52g-C NewEngine authority assertion missing valid=1." | tee -a "$LOG_FILE"
    exit 1
fi

stop_following_line="$(grep -F '[PartyBotSimulator] StopFollowingAction:' "$LOG_FILE" | tail -n 1)"
for expected in \
    "registered=1" "snapshot=1" "staleTargetRejected=1" \
    "stopped=1" "pointMovementPreserved=1"; do
    if [[ "$stop_following_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] StopFollowingAction fixture assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: StopFollowingAction rejected a stale follow-target snapshot, expired only the matching native FollowMovementGenerator through MovementExpired(false), and preserved an unrelated PointMovementGenerator." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The StopFollowingAction Core PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F41 simulator point movement validated the Bot actor GUID and exact Map/instance binding before Core movement dispatch." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F41 Core action preflight PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi


if ! grep -Fq "[PartyBotSimulator] PASS: PartyBotEngine selected a formation destination and the Core PointMovementGenerator moved the actor to it." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core PointMovementGenerator PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi


if ! grep -Fq "[PartyBotSimulator] PASS: PartyBotEngine selected Core MoveFollow and the native FollowMovementGenerator tracked the Main Tank after it relocated." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core FollowMovementGenerator PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: Core Player FollowMovementGenerator paused while its non-triggered Lesser Heal cast was pending and resumed tracking the Main Tank after the cast completed." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Player follow/cast safety PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: PartyBotEngine retargeted native Core FollowMovementGenerator to the new Main Tank and recovered after that target disappeared." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core follow retarget/recovery PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: Core Player Spell::CheckCast rejected a heal through a real closed GameObject collision model without applying healing, spending mana or starting a cast;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Player heal LOS rejection PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: Core Player::ResurrectPlayer emitted exactly one dead-to-alive observer transition after tank death recovery snapshots were captured." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Player resurrection observer lifecycle PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: Core Player::SetDeathState invoked the observer for JUST_DIED and CORPSE, while the alive-state transition filter emitted exactly one alive-to-dead event." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Player alive-state observer lifecycle PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: PartyBotAI emitted encounter-correlated death and resurrection trace records through Core PlayerAI callbacks, while the repeated CORPSE state was suppressed." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The PartyBotAI encounter lifecycle trace PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Eq "event=death .*alive_before=1 alive_after=0" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The formatted PartyBotAI death trace record was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Eq "event=resurrect .*alive_before=0 alive_after=1" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The formatted PartyBotAI resurrection trace record was not found." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: real Core DealDamage and Player::ResurrectPlayer produced one sampled health, death and resurrection trace for a non-PlayerBots Group member;" "$LOG_FILE"; then
    echo "[PartyBotSimulator] Missing non-PlayerBots party-member state trace PASS marker." | tee -a "$LOG_FILE"
    exit 1
fi

human_member_guid="$(grep -F "PASS: real Core DealDamage and Player::ResurrectPlayer produced one sampled health, death and resurrection trace for a non-PlayerBots Group member;" "$LOG_FILE" | grep -Eo 'member_guid=[0-9]+' | tail -n 1 | cut -d= -f2)"
if [[ -z "$human_member_guid" ]]; then
    echo "[PartyBotSimulator] Could not extract the non-PlayerBots member GUID from the F14 PASS marker." | tee -a "$LOG_FILE"
    exit 1
fi
for event in party_member_health party_member_death party_member_resurrect; do
    event_count="$(grep -Ec "\[PartyBotEngineTrace\].*event=$event .*member_guid=$human_member_guid([[:space:]]|$)" "$LOG_FILE" || true)"
    if [[ "$event_count" != "1" ]]; then
        echo "[PartyBotSimulator] Expected exactly one $event record for member $human_member_guid, found $event_count." | tee -a "$LOG_FILE"
        exit 1
    fi
done

if ! grep -Fq "[PartyBotSimulator] PASS: server-shutdown hook closed an active shared encounter and consumed exactly one reserved terminal admission across two PartyBotAI instances." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Missing server-shutdown encounter-flush PASS marker." | tee -a "$LOG_FILE"
    exit 1
fi
shutdown_end_count="$(grep -Ec '\[PartyBotEngineTrace\].*event=encounter_end .*reason=server_shutdown([^[:alnum:]_]|$)' "$LOG_FILE" || true)"
if [[ "$shutdown_end_count" != "1" ]]; then
    echo "[PartyBotSimulator] Expected exactly one server_shutdown encounter_end record, found $shutdown_end_count." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: source Map::Remove retained an encounter while another PartyBotAI remained, then the last bot closed the old map shard exactly once before both Players were re-added." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Missing source-map last-bot departure PASS marker." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: a real five-Player Group left the source Map, closed its last-PartyBot encounter exactly once, reacquired a distinct destination-map coordinator through PartyBotAI::UpdatePartyBotEngine, started a new encounter from the destination roster, then closed it, removed its temporary GroupBind and restored every Player to the source instance." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Missing Core-backed source-to-destination dungeon-map transfer PASS marker." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: Core-backed PartyBotEngine prioritised trigger telemetry by actionable active state, then active-empty, then inactive; cadence-skipped rows were deprioritised by the four-row cap, while healer-candidate attribution remained intact." "$LOG_FILE"; then
    echo "[PartyBotSimulator] Missing Core-backed prioritised trigger telemetry PASS marker." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Eq '\[PartyBotEngineTrace\].*event=trigger_summary .*total=8 evaluated=5 active=2 inactive=3 cadence_skipped=3 omitted=0 detail_limit=4 detail_omitted=4' "$LOG_FILE"; then
    echo "[PartyBotSimulator] Missing formatted trigger summary with expected priority-sample omission counts." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Eq '\[PartyBotEngineTrace\].*event=trigger .*strategy=healing_triage trigger_name=healing_triage interval_ms=0 status=active candidates=1' "$LOG_FILE"; then
    echo "[PartyBotSimulator] Missing formatted active healer trigger row." | tee -a "$LOG_FILE"
    exit 1
fi
trigger_summary_line="$(grep -nE '\[PartyBotEngineTrace\].*event=trigger_summary .*total=8 evaluated=5 active=2 inactive=3 cadence_skipped=3 omitted=0 detail_limit=4 detail_omitted=4' "$LOG_FILE" | tail -n1 | cut -d: -f1 || true)"
trigger_encounter_id=""
if [[ -n "$trigger_summary_line" ]]; then
    trigger_encounter_id="$(sed -n "${trigger_summary_line}p" "$LOG_FILE" | sed -E 's/.*encounter_id=([0-9]+).*/\1/')"
fi
active_empty_line="$(grep -nE "\\[PartyBotEngineTrace\\].*encounter_id=${trigger_encounter_id} .*event=trigger .*strategy=simulator_trace_active_empty trigger_name=simulator_trace_active_empty .*status=active candidates=0" "$LOG_FILE" | head -n1 | cut -d: -f1 || true)"
tank_line="$(grep -nE "\\[PartyBotEngineTrace\\].*encounter_id=${trigger_encounter_id} .*event=trigger .*strategy=tank_target trigger_name=tank_target .*status=inactive" "$LOG_FILE" | head -n1 | cut -d: -f1 || true)"
taunt_diagnostic_line="$(grep -nE "\\[PartyBotEngineTrace\\].*encounter_id=${trigger_encounter_id} .*event=trigger .*strategy=tank_target trigger_name=tank_warrior_taunt_diagnostic .*status=inactive" "$LOG_FILE" | head -n1 | cut -d: -f1 || true)"
if [[ -z "$trigger_encounter_id" || -z "$active_empty_line" || -z "$tank_line" || -z "$taunt_diagnostic_line" ]] || (( active_empty_line >= tank_line || tank_line >= taunt_diagnostic_line )); then
    echo "[PartyBotSimulator] Trigger detail rows were not emitted in the expected actionable-first order." | tee -a "$LOG_FILE"
    exit 1
fi
if ! grep -Eq '\[PartyBotEngineTrace\].*event=candidate .*strategy=healing_triage trigger_name=healing_triage action=shadow_heal_triage' "$LOG_FILE"; then
    echo "[PartyBotSimulator] Missing candidate-to-trigger correlation record." | tee -a "$LOG_FILE"
    exit 1
fi
map_leave_end_count="$(grep -Ec '\[PartyBotEngineTrace\].*event=encounter_end .*reason=last_partybot_left_map([^[:alnum:]_]|$)' "$LOG_FILE" || true)"
if [[ "$map_leave_end_count" != "3" ]]; then
    echo "[PartyBotSimulator] Expected exactly three last_partybot_left_map encounter_end records (F16 source close plus F27 source/destination closes), found $map_leave_end_count." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: two real PartyBotAI instances shared one coordinator detail budget, admitted 1,024 target-change events, emitted one trace_limit on overflow and suppressed subsequent detail events." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The PartyBotAI shared encounter trace budget PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

global_detail_limit_count=$(grep -Ec '\[PartyBotEngineTrace\].*event=trace_limit .*reason=detail_budget_exhausted' "$LOG_FILE" || true)
if [[ "$global_detail_limit_count" -ne 1 ]]; then
    echo "[PartyBotSimulator] Expected exactly one encounter-wide detail trace_limit marker; found $global_detail_limit_count." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: Core death cleanup removed Main Tank and healer references from both adds; SelectHostileTarget retargeted first to the surviving healer and then to the surviving DPS, and PartySnapshotBuilder copied both post-death states." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Core Tank/Healer death-reference recovery PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: Lesser Heal with a positive flat spell_threat row healed a same-Group Player with no hostile references and produced no ThreatManager delta." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F53d positive-flat/no-hostile-reference Core heal marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: a zero spell_threat Lesser Heal produced only the predicted Core healing-assist threat on both hostile references, with no flat-threat impact." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F53d zero-flat Core threat parity marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: zero flat-threat direct heal matched Core assist-only threat on both hostile references, and the original spell_threat rows were restored." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F53d zero-flat spell_threat restoration marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: a real nonzero positive spell_threat row on Lesser Heal produced the exact per-hostile flat-threat component for both Core ThreatManagers, while total direct-heal threat remained within the assist-plus-flat upper bound and the disposable DB row was restored." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F53c positive flat spell-threat Core parity marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: one real five-Player Core Group passed initial roster/cache validation, two Core hostile adds switched from Main Tank to healer through assist-threat, final threat values and both reachable/unreachable per-reference melee states matched Core, and all Group/session cleanup succeeded." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The combined five-Player Group and multi-add/healer-threat PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "meleeReachability=4/4 reachable=2 unreachable=2" "$LOG_FILE"; then
    echo "[PartyBotSimulator] Expected two reachable and two unreachable per-reference melee-reachability parity checks." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: PartySnapshotBuilder discovered a non-current-victim hostile through a party member HostileRefManager and copied its offline threat reference state." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The non-victim/offline HostileRefManager snapshot PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: PartyBotEngine refused Core MovePoint while the mover had CAN_NOT_MOVE or POSSESSED state." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The MovePoint control-safety PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: Core Player CastSpell rejected a stale out-of-range heal and a late no-mana heal without applying effects, consuming mana, starting a cast or setting GCD." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Player heal range/resource revalidation PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: Engine-selected Player movement interrupted a pending Core Lesser Heal cast without applying the heal." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The Player movement-cast-interruption PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: created, ran a bounded Core Creature combat/threat scenario and deleted map" "$LOG_FILE"; then
    echo "[PartyBotSimulator] The map/combat lifecycle PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F50 real PartyBotAI::UpdateAI registered the production FollowPartyLeader strategy, selected the value-only Group leader GUID, and executed the Core FollowMovementGenerator without entering Legacy policy or registering simulator-only candidate strategies." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F50 production NewEngine follow PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

if ! grep -Fq "[PartyBotSimulator] PASS: F51 production state transitions stopped the native Follow when combat began and resumed Group-leader Follow after combat ended, using only NewEngine actions with zero Legacy policy entry/dispatch." "$LOG_FILE"; then
    echo "[PartyBotSimulator] The F51 combat interruption/recovery state-machine PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

for expected in "listener=1" "otherHealerSeeded=1" "ownReservationCreated=1" "ownReservationReleased=1" "otherHealerPreserved=1"; do
    if ! grep -F "[PartyBotSimulator] F54b real Core heal reservation lifecycle:" "$LOG_FILE" | grep -F "$expected" >/dev/null; then
        echo "[PartyBotSimulator] ERROR: F54b real Core heal reservation lifecycle is missing required state: $expected" >&2
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F54b a real Core direct heal created an action-scoped Heal reservation" "$LOG_FILE" >/dev/null

f54c_state_line="$(grep -F '[PartyBotSimulator] F54c real Core healing forecast:' "$LOG_FILE" | tail -n 1)"
for expected in "engineCastSkipped=1" "externalDirectCaptured=1" "hotCaptured=1" "allSchoolAbsorbCaptured=1"; do
    if [[ "$f54c_state_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F54c Core healing-forecast assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F54c live Core snapshot skipped an Engine-owned heal already covered by its Heal reservation" "$LOG_FILE" >/dev/null

f56e_line="$(grep -F '[PartyBotSimulator] F56e Flash of Light ScriptEffect child-heal:' "$LOG_FILE" | tail -n 1)"
for expected in "rootSpell=19750" "childSpell=19993" "factory=1" "init=1" "check=1" "acceptedCheck=1" "rejectedCheck=0" "effect=1" "effect0=1" "hit=1" "refs=2" "noFlatThreat=1" "recipientThreatPreserved=1" "actualHealerThreat=" "callbackParity=1" "threatParity=1" "scriptSlotRestored=1"; do
    if [[ "$f56e_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56e Flash of Light ScriptEffect assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F56e executed the real Vanilla Flash of Light Paladin ScriptEffect branch, observed ScriptMgr create the exact 19993 child-heal SpellScript and effect callback, measured its effective heal and matched both hostile ThreatManager deltas to Core's heal-assist formula with no flat spell-threat bonus; the temporary ScriptMgr slot was restored." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F56e Flash of Light ScriptEffect PASS marker was not found." | tee -a "$LOG_FILE"
    exit 1
fi

f56i_line="$(grep -F '[PartyBotSimulator] F56i ScriptEffect recipient isolation:' "$LOG_FILE" | tail -n 1)"
for expected in "rootSpell=19750" "childSpell=19993" "targetRefs=2" "decoyRefs=1" "exactTarget=1" "decoyUnhealed=1" "recipientThreatPreserved=1" "noThreatLeak=1" "threatParity=1" "callbackParity=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56i_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56i ScriptEffect recipient-isolation assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F56i proved the Vanilla Flash of Light ScriptEffect child heal is confined to its exact recipient: the decoy recipient remained unchanged, its hostile reference received no healer threat, the healed recipient's complete hostile-reference set matched Core's heal-assist split, and script/actor cleanup passed." "$LOG_FILE" >/dev/null

f56j_line="$(grep -F '[PartyBotSimulator] F56j ScriptEffect child CheckCast veto:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "factory=1" "init=1" "check=1" "acceptedCheck=0" "rejectedCheck=1" "effect=0" "effect0=0" "hit=0" "healerThreatDelta=0.000/0.000" "decoyHealerThreatDelta=0.000" "recipientThreatDelta=0.000/0.000" "decoyRecipientThreatDelta=0.000" "noEffects=1"; do
    if [[ "$f56j_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56j ScriptEffect child-veto assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F56j proved Core OnCheckCast vetoed the real Flash of Light child 19993 before its effect callbacks; the parent ScriptEffect completed but neither recipient health nor any healer/recipient ThreatManager entry changed." "$LOG_FILE" >/dev/null

f56k_line="$(grep -F '[PartyBotSimulator] F56k ScriptEffect inverse recipient/reference split:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "targetRefs=2" "decoyRefs=1" "targetHealerThreatDelta=0.000/0.000" "targetRecipientThreatDelta=0.000/0.000" "decoyRecipientThreatDelta=0.000" "expectedDecoyPerReference=" "actualDecoyHealerThreat=" "callbackParity=1" "noCrossRecipientThreat=1" "threatParity=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56k_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56k inverse recipient/reference assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F56k verified the inverse Flash of Light ScriptEffect recipient/reference split: the one-reference decoy was healed and received its full Core heal-assist share, while the two-reference recipient and its hostile entries remained unchanged." "$LOG_FILE" >/dev/null

f56l_line="$(grep -F '[PartyBotSimulator] F56l ScriptEffect child OnEffectExecute veto:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "factory=1" "init=1" "check=1" "acceptedCheck=1" "rejectedCheck=0" "start=1" "onCast=1" "effect=1" "effect0=1" "suppressedEffect=1" "hit=1" "afterHit=1" "finish=1" "targetHealthUnchanged=1" "decoyHealthUnchanged=1" "healerThreatDelta=0.000/0.000" "decoyHealerThreatDelta=0.000" "recipientThreatDelta=0.000/0.000" "decoyRecipientThreatDelta=0.000" "noEffects=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56l_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56l ScriptEffect child-effect-veto assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F56l accepted the real Flash of Light child cast but vetoed its 19993 Heal effect in OnEffectExecute before SpellEffects dispatch; neither recipient health nor any healer/recipient ThreatManager entry changed, and child finish plus script/actor cleanup completed." "$LOG_FILE" >/dev/null

f56m_line="$(grep -F '[PartyBotSimulator] F56m inverse-recipient ScriptEffect child CheckCast rejection:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "factory=1" "init=1" "check=1" "acceptedCheck=0" "rejectedCheck=1" "start=0" "onCast=0" "effect=0" "effect0=0" "suppressedEffect=0" "hit=0" "afterHit=0" "finish=0" "targetHealthUnchanged=1" "decoyHealthUnchanged=1" "healerThreatDelta=0.000/0.000" "decoyHealerThreatDelta=0.000" "recipientThreatDelta=0.000/0.000" "decoyRecipientThreatDelta=0.000" "noEffects=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56m_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56m inverse-recipient child rejection assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F56m rejected the real Flash of Light child 19993 for the inverse one-reference recipient before start/effect callbacks; both recipient HP values and all healer/recipient ThreatManager entries remained unchanged, and script/actor cleanup completed." "$LOG_FILE" >/dev/null

f56n_line="$(grep -F '[PartyBotSimulator] F56n successful Flash of Light child callback completion:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "factory=1" "init=1" "check=1" "acceptedCheck=1" "rejectedCheck=0" "start=1" "onCast=1" "effect=1" "effect0=1" "suppressedEffect=0" "hit=1" "afterHit=1" "finish=1" "targetHealthUnchanged=1" "decoyHealed=1" "healerThreatDelta=0.000/0.000" "decoyHealerThreatDelta=" "expectedDecoyPerReference=" "targetRecipientThreatDelta=0.000/0.000/0.000" "decoyRecipientThreatDelta=0.000/0.000/0.000" "callbackParity=1" "threatParity=1" "noCrossRecipientThreat=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56n_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56n successful child callback assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F56n completed a real successful 19750→19993 child Heal for the inverse one-reference recipient; OnHit, OnAfterHit and OnSuccessfulFinish each ran once, the one hostile reference received the exact Core heal-assist share, and no control/recipient threat entry changed." "$LOG_FILE" >/dev/null

f56o_line="$(grep -F '[PartyBotSimulator] F56o child target death after accepted CheckCast:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "factory=1" "init=1" "check=1" "acceptedCheck=1" "rejectedCheck=0" "start=1" "onCast=1" "invalidated=1" "finish=1" "controlHealth=1/1" "decoyHealth=1/0" "decoyHealGain=0" "healerThreatDelta=0.000/0.000" "decoyHealerThreatDelta=0.000" "targetRecipientThreatDelta=0.000/0.000" "callbacksOrdered=1" "targetInvalidated=1" "noHeal=1" "noThreat=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56o_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56o post-CheckCast target-death assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F56o invalidated the real 19993 recipient after OnCheckCast accepted and from OnSuccessfulStart; Core applied no child Heal or heal-assist threat, and the independent control recipient remained unchanged." "$LOG_FILE" >/dev/null

f56p_line="$(grep -F '[PartyBotSimulator] F56p child impact-time hostile-reference expansion:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "factory=1" "init=1" "check=1" "acceptedCheck=1" "rejectedCheck=0" "start=1" "onCast=1" "effect=1" "effect0=1" "hit=1" "afterHit=1" "finish=1" "addedReference=1" "initialRecipientRefs=1" "finalRecipientRefs=2" "controlHealth=1/1" "decoyRecipientThreatDelta=0.000/0.000" "controlRecipientThreatDelta=0.000/0.000" "callbacksOrdered=1" "threatParity=1" "noCrossRecipientThreat=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56p_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56p impact-time recipient-reference assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
# Heal amount and per-reference threat are Core-derived and may vary with the
# real child spell's effective heal. Validate the measured health delta and
# compare every hostile threat delta to the expected value emitted by the
# simulator's independently checked Core formula; do not pin one RNG outcome.
python3 - "$f56p_line" <<'PY'
import math
import re
import sys

line = sys.argv[1]
fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", line))

def fail(message):
    print(f"[PartyBotSimulator] F56p dynamic impact assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def required(name):
    value = fields.get(name)
    if value is None:
        fail(f"missing {name}")
    return value

try:
    before, after = (int(value) for value in required("decoyHealth").split("/"))
    heal_gain = int(required("decoyHealGain"))
    expected_per_reference = float(required("expectedPerReference"))
    threat_deltas = [float(value) for value in required("healerThreatDelta").split("/")]
except (TypeError, ValueError):
    fail("malformed dynamic health or threat values")

if before != 1:
    fail(f"unexpected decoy health baseline {before}")
if heal_gain <= 0 or after - before != heal_gain:
    fail(f"decoy HP delta {after - before} does not equal effective heal {heal_gain}")
if not math.isfinite(expected_per_reference) or expected_per_reference <= 0:
    fail(f"invalid Core-derived expected per-reference threat {expected_per_reference}")
if len(threat_deltas) != 3 or not all(math.isfinite(value) for value in threat_deltas):
    fail("expected three finite hostile threat deltas")

expected_deltas = (expected_per_reference, 0.0, expected_per_reference)
for index, (actual, expected) in enumerate(zip(threat_deltas, expected_deltas)):
    if abs(actual - expected) > 0.02:
        fail(f"hostile[{index}] threat delta {actual:.3f} != Core-derived {expected:.3f}")

print(
    "[PartyBotSimulator] PASS: F56p dynamic impact values "
    f"healGain={heal_gain} expectedPerReference={expected_per_reference:.3f} "
    f"threat={threat_deltas[0]:.3f}/{threat_deltas[1]:.3f}/{threat_deltas[2]:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56p added a second live hostile reference to the real 19993 child recipient after CheckCast acceptance; Core split the child heal-assist threat over the updated two-reference set and left control/recipient threat entries unchanged." "$LOG_FILE" >/dev/null

f56q_line="$(grep -F '[PartyBotSimulator] F56q child impact-time hostile-reference contraction:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "factory=1" "init=1" "check=1" "acceptedCheck=1" "rejectedCheck=0" "start=1" "onCast=1" "effect=1" "effect0=1" "hit=1" "afterHit=1" "finish=1" "removedReference=1" "initialRecipientRefs=2" "finalRecipientRefs=1" "controlHealth=1/1" "controlRecipientThreatDelta=0.000/0.000" "removedReferenceThreatAfter=0.000" "callbacksOrdered=1" "threatParity=1" "noCrossRecipientThreat=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56q_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56q impact-time recipient-reference assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
# The Core fixture must heal using the contracted live reference set. Validate
# its random effective heal, full remaining-reference share and explicit
# removal of the departed recipient-side threat row.
python3 - "$f56q_line" <<'PY'
import math
import re
import sys

line = sys.argv[1]
fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", line))

def fail(message):
    print(f"[PartyBotSimulator] F56q dynamic contraction assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def required(name):
    value = fields.get(name)
    if value is None:
        fail(f"missing {name}")
    return value

try:
    before, after = (int(value) for value in required("decoyHealth").split("/"))
    heal_gain = int(required("decoyHealGain"))
    expected_per_reference = float(required("expectedPerReference"))
    healer_deltas = [float(value) for value in required("healerThreatDelta").split("/")]
    removed_threat_before, removed_threat_after = (
        float(value) for value in required("removedRecipientThreat").split("/")
    )
    recipient_deltas = [float(value) for value in required("decoyRecipientThreatDelta").split("/")]
except (TypeError, ValueError):
    fail("malformed dynamic health, threat or reference-removal values")

if before != 1 or heal_gain <= 0 or after - before != heal_gain:
    fail(f"effective heal {heal_gain} does not match decoy HP delta {after - before}")
if not math.isfinite(expected_per_reference) or expected_per_reference <= 0:
    fail(f"invalid Core-derived expected per-reference threat {expected_per_reference}")
if len(healer_deltas) != 3 or not all(math.isfinite(value) for value in healer_deltas):
    fail("expected three finite hostile healer-threat deltas")
expected_healer_deltas = (expected_per_reference, 0.0, 0.0)
for index, (actual, expected) in enumerate(zip(healer_deltas, expected_healer_deltas)):
    if abs(actual - expected) > 0.02:
        fail(f"hostile[{index}] threat delta {actual:.3f} != expected {expected:.3f}")
if not math.isfinite(removed_threat_before) or removed_threat_before <= 0:
    fail("removed hostile did not have a positive pre-removal recipient threat row")
if not math.isfinite(removed_threat_after) or abs(removed_threat_after) > 0.02:
    fail(f"removed hostile retained recipient threat {removed_threat_after:.3f}")
if len(recipient_deltas) != 2 or not all(math.isfinite(value) for value in recipient_deltas):
    fail("expected both retained and removed recipient-side threat deltas")
expected_recipient_deltas = (0.0, -removed_threat_before)
for index, (actual, expected) in enumerate(zip(recipient_deltas, expected_recipient_deltas)):
    if abs(actual - expected) > 0.02:
        fail(f"recipient-side row[{index}] delta {actual:.3f} != expected {expected:.3f}")

print(
    "[PartyBotSimulator] PASS: F56q dynamic contraction values "
    f"healGain={heal_gain} expectedPerReference={expected_per_reference:.3f} "
    f"healerThreat={healer_deltas[0]:.3f}/{healer_deltas[1]:.3f}/{healer_deltas[2]:.3f} "
    f"removedRecipientThreat={removed_threat_before:.3f}/{removed_threat_after:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56q removed the secondary live hostile reference after child CheckCast acceptance; Core credited the full one-reference Heal assist only to the remaining hostile and removed the deleted reference's recipient threat entry." "$LOG_FILE" >/dev/null

f56r_line="$(grep -F '[PartyBotSimulator] F56r child OnEffectExecute hostile-reference contraction:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "factory=1" "init=1" "check=1" "acceptedCheck=1" "rejectedCheck=0" "start=1" "onCast=1" "effect=1" "effect0=1" "removedOnEffect=1" "hit=1" "afterHit=1" "finish=1" "initialRecipientRefs=2" "finalRecipientRefs=1" "controlHealth=1/1" "controlRecipientThreatDelta=0.000/0.000" "removedReferenceThreatAfter=0.000" "callbacksOrdered=1" "threatParity=1" "noCrossRecipientThreat=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56r_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56r effect-time recipient-reference assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
# The Core fixture must use the one-reference topology at the exact effect
# callback boundary. Check the dynamic heal amount, Core-derived threat share
# and removal of the departed recipient-side row without pinning RNG.
python3 - "$f56r_line" <<'PY'
import math
import re
import sys

line = sys.argv[1]
fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", line))

def fail(message):
    print(f"[PartyBotSimulator] F56r dynamic effect-time contraction assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def required(name):
    value = fields.get(name)
    if value is None:
        fail(f"missing {name}")
    return value

try:
    before, after = (int(value) for value in required("decoyHealth").split("/"))
    heal_gain = int(required("decoyHealGain"))
    expected_per_reference = float(required("expectedPerReference"))
    healer_deltas = [float(value) for value in required("healerThreatDelta").split("/")]
    removed_threat_before, removed_threat_after = (
        float(value) for value in required("removedRecipientThreat").split("/")
    )
    recipient_deltas = [float(value) for value in required("decoyRecipientThreatDelta").split("/")]
except (TypeError, ValueError):
    fail("malformed dynamic health, threat or reference-removal values")

if before != 1 or heal_gain <= 0 or after - before != heal_gain:
    fail(f"effective heal {heal_gain} does not match decoy HP delta {after - before}")
if not math.isfinite(expected_per_reference) or expected_per_reference <= 0:
    fail(f"invalid Core-derived expected per-reference threat {expected_per_reference}")
if len(healer_deltas) != 3 or not all(math.isfinite(value) for value in healer_deltas):
    fail("expected three finite hostile healer-threat deltas")
expected_healer_deltas = (expected_per_reference, 0.0, 0.0)
for index, (actual, expected) in enumerate(zip(healer_deltas, expected_healer_deltas)):
    if abs(actual - expected) > 0.02:
        fail(f"hostile[{index}] threat delta {actual:.3f} != expected {expected:.3f}")
if not math.isfinite(removed_threat_before) or removed_threat_before <= 0:
    fail("removed hostile did not have a positive pre-removal recipient threat row")
if not math.isfinite(removed_threat_after) or abs(removed_threat_after) > 0.02:
    fail(f"removed hostile retained recipient threat {removed_threat_after:.3f}")
if len(recipient_deltas) != 2 or not all(math.isfinite(value) for value in recipient_deltas):
    fail("expected both retained and removed recipient-side threat deltas")
expected_recipient_deltas = (0.0, -removed_threat_before)
for index, (actual, expected) in enumerate(zip(recipient_deltas, expected_recipient_deltas)):
    if abs(actual - expected) > 0.02:
        fail(f"recipient-side row[{index}] delta {actual:.3f} != expected {expected:.3f}")

print(
    "[PartyBotSimulator] PASS: F56r dynamic effect-time contraction values "
    f"healGain={heal_gain} expectedPerReference={expected_per_reference:.3f} "
    f"healerThreat={healer_deltas[0]:.3f}/{healer_deltas[1]:.3f}/{healer_deltas[2]:.3f} "
    f"removedRecipientThreat={removed_threat_before:.3f}/{removed_threat_after:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56r removed the secondary hostile reference inside the accepted child OnEffectExecute callback immediately before Core Heal dispatch; the surviving reference received the complete assist-threat share and the removed recipient row was cleared." "$LOG_FILE" >/dev/null

f56s_line="$(grep -F '[PartyBotSimulator] F56s two-root exact-recipient/shared-hostile isolation:' "$LOG_FILE" | tail -n 1)"
for expected in "targetRootCastResult=255" "decoyRootCastResult=255" "targetRefs=2/2" "decoyRefs=2/2" "targetRootCallbacks=1" "decoyRootCallbacks=1" "targetRootIsolated=1" "decoyRootIsolated=1" "referenceSetsExact=1" "recipientRowsUnchanged=1" "threatParity=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56s_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56s cross-root exact-recipient assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
# Validate each root independently, then verify the shared hostile's total is
# exactly the sum of both recipient-specific Core heal-assist shares.
python3 - "$f56s_line" <<'PY'
import math
import re
import sys

line = sys.argv[1]
fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", line))

def fail(message):
    print(f"[PartyBotSimulator] F56s dynamic cross-root isolation assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def required(name):
    value = fields.get(name)
    if value is None:
        fail(f"missing {name}")
    return value

try:
    target_health = [int(value) for value in required("targetHealth").split("/")]
    decoy_health = [int(value) for value in required("decoyHealth").split("/")]
    target_gain = int(required("targetHealGain"))
    decoy_gain = int(required("decoyHealGain"))
    target_expected = float(required("expectedTargetPerReference"))
    decoy_expected = float(required("expectedDecoyPerReference"))
    target_deltas = [float(value) for value in required("targetRootHealerThreatDelta").split("/")]
    decoy_deltas = [float(value) for value in required("decoyRootHealerThreatDelta").split("/")]
    shared_total = float(required("sharedHostileTotalThreatDelta"))
    expected_shared = float(required("expectedSharedTotal"))
    recipient_deltas = [float(value) for value in required("recipientThreatDelta").split("/")]
except (TypeError, ValueError):
    fail("malformed health/threat values")

if len(target_health) != 3 or len(decoy_health) != 3:
    fail("expected three health checkpoints for each recipient")
if target_health[0] != 1 or target_gain <= 0 or target_health[1] - target_health[0] != target_gain:
    fail("first root effective heal does not match target HP delta")
if target_health[2] != target_health[1]:
    fail("second root changed the first root's target")
if decoy_health[0] != 1 or decoy_health[1] != decoy_health[0]:
    fail("first root changed the second root's recipient")
if decoy_gain <= 0 or decoy_health[2] - decoy_health[1] != decoy_gain:
    fail("second root effective heal does not match decoy HP delta")
if not math.isfinite(target_expected) or target_expected <= 0:
    fail("invalid first-root Core expected per-reference share")
if not math.isfinite(decoy_expected) or decoy_expected <= 0:
    fail("invalid second-root Core expected per-reference share")
if len(target_deltas) != 3 or len(decoy_deltas) != 3:
    fail("expected three hostile threat deltas per root")
expected_target = (target_expected, target_expected, 0.0)
expected_decoy = (decoy_expected, 0.0, decoy_expected)
for root_name, actuals, expecteds in (
    ("target", target_deltas, expected_target),
    ("decoy", decoy_deltas, expected_decoy),
):
    for index, (actual, expected) in enumerate(zip(actuals, expecteds)):
        if not math.isfinite(actual) or abs(actual - expected) > 0.02:
            fail(f"{root_name} root hostile[{index}] delta {actual:.3f} != {expected:.3f}")
if not math.isfinite(shared_total) or not math.isfinite(expected_shared):
    fail("non-finite shared-hostile total")
if abs(shared_total - (target_expected + decoy_expected)) > 0.02 or abs(expected_shared - (target_expected + decoy_expected)) > 0.02:
    fail("shared hostile did not receive exactly the sum of both root-local shares")
if len(recipient_deltas) != 4 or not all(math.isfinite(value) and abs(value) <= 0.02 for value in recipient_deltas):
    fail("recipient-side threat rows changed or were not fully reported")

print(
    "[PartyBotSimulator] PASS: F56s dynamic two-root isolation "
    f"targetHeal={target_gain} decoyHeal={decoy_gain} "
    f"targetShare={target_expected:.3f} decoyShare={decoy_expected:.3f} "
    f"sharedHostileTotal={shared_total:.3f} recipientRowsUnchanged=1."
)
PY
grep -F "[PartyBotSimulator] PASS: F56s kept two separate Flash of Light roots isolated across their exact recipients; a shared hostile received the sum of each recipient's per-reference assist threat, while each unique hostile received only its own root share and recipient-side rows stayed unchanged." "$LOG_FILE" >/dev/null

f56t_line="$(grep -F '[PartyBotSimulator] F56t failed-root then independent-root isolation:' "$LOG_FILE" | tail -n 1)"
for expected in "priorRootNoThreat=1" "failedRootTargetInvalidated=1" "rootCastResult=255" "targetRefs=2/2" "callbacksComplete=1" "targetIsolated=1" "referenceSetExact=1" "recipientRowsUnchanged=1" "threatParity=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56t_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56t cross-root recovery assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56t_line" <<'PY'
import math
import re
import sys

line = sys.argv[1]
fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", line))

def fail(message):
    print(f"[PartyBotSimulator] F56t dynamic cross-root recovery assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def required(name):
    value = fields.get(name)
    if value is None:
        fail(f"missing {name}")
    return value

try:
    target_health = [int(value) for value in required("targetHealth").split("/")]
    failed_decoy_health = [int(value) for value in required("failedRootDecoyHealth").split("/")]
    target_gain = int(required("targetHealGain"))
    expected = float(required("expectedPerReference"))
    healer_deltas = [float(value) for value in required("healerThreatDelta").split("/")]
    recipient_deltas = [float(value) for value in required("recipientThreatDelta").split("/")]
except (TypeError, ValueError):
    fail("malformed health/threat values")

if len(target_health) != 2 or target_health[0] != 1 or target_gain <= 0 or target_health[1] - target_health[0] != target_gain:
    fail("valid root effective heal does not match target HP delta")
if len(failed_decoy_health) != 2 or failed_decoy_health != [1, 0]:
    fail("the preceding root did not leave its exact recipient dead without healing")
if len(healer_deltas) != 3 or not math.isfinite(expected) or expected <= 0:
    fail("missing or invalid per-reference Core threat expectation")
for index, (actual, wanted) in enumerate(zip(healer_deltas, (expected, expected, 0.0))):
    if not math.isfinite(actual) or abs(actual - wanted) > 0.02:
        fail(f"valid root hostile[{index}] delta {actual:.3f} != expected {wanted:.3f}")
if len(recipient_deltas) != 3 or not all(math.isfinite(value) and abs(value) <= 0.02 for value in recipient_deltas):
    fail("recipient-side threat rows changed or were not fully reported")

print(
    "[PartyBotSimulator] PASS: F56t dynamic failed-root recovery "
    f"targetHeal={target_gain} expectedPerReference={expected:.3f} "
    f"healerThreat={healer_deltas[0]:.3f}/{healer_deltas[1]:.3f}/{healer_deltas[2]:.3f} "
    "failedRootNoThreat=1 recipientRowsUnchanged=1."
)
PY
grep -F "[PartyBotSimulator] PASS: F56t followed an invalidated-after-CheckCast ScriptEffect child with a separate successful root; the second root healed only its live recipient, credited only that recipient's exact hostile references, and left the failed root's unique hostile without healer threat." "$LOG_FILE" >/dev/null

f56u_line="$(grep -F '[PartyBotSimulator] F56u suppressed child effect then independent-root recovery:' "$LOG_FILE" | tail -n 1)"
for expected in "failedRootCastResult=255" "validRootCastResult=255" "targetRefs=2/2" "suppressedCallbacksComplete=1" "validCallbacksComplete=1" "suppressedRootNoImpact=1" "validRootIsolated=1" "referenceSetExact=1" "recipientRowsUnchanged=1" "threatParity=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56u_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56u suppressed-effect recovery assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56u_line" <<'PY'
import math
import re
import sys

line = sys.argv[1]
fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", line))

def fail(message):
    print(f"[PartyBotSimulator] F56u dynamic suppressed-effect recovery assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def required(name):
    value = fields.get(name)
    if value is None:
        fail(f"missing {name}")
    return value

try:
    target_health = [int(value) for value in required("targetHealth").split("/")]
    heal_gain = int(required("validRootHealGain"))
    suppressed = [float(value) for value in required("suppressedRootThreatDelta").split("/")]
    healer = [float(value) for value in required("healerThreatDelta").split("/")]
    expected = float(required("expectedPerReference"))
    recipient = [float(value) for value in required("recipientThreatDelta").split("/")]
except (TypeError, ValueError):
    fail("malformed health/threat values")

if len(target_health) != 3 or target_health[0] != 1 or target_health[1] != 1:
    fail("suppressed root changed recipient health or invalid initial state")
if heal_gain <= 0 or target_health[2] - target_health[1] != heal_gain:
    fail("independent successful root heal does not match Core HP delta")
if len(suppressed) != 3 or not all(math.isfinite(v) and abs(v) <= 0.02 for v in suppressed):
    fail("suppressed child effect produced healer threat")
if len(healer) != 3 or not math.isfinite(expected) or expected <= 0:
    fail("missing or invalid independent-root Core threat expectation")
for index, (actual, wanted) in enumerate(zip(healer, (expected, expected, 0.0))):
    if not math.isfinite(actual) or abs(actual - wanted) > 0.02:
        fail(f"valid root hostile[{index}] delta {actual:.3f} != expected {wanted:.3f}")
if len(recipient) != 2 or not all(math.isfinite(v) and abs(v) <= 0.02 for v in recipient):
    fail("recipient-side threat rows changed or were not fully reported")

print(
    "[PartyBotSimulator] PASS: F56u dynamic suppressed-effect isolation "
    f"validRootHeal={heal_gain} expectedPerReference={expected:.3f} "
    f"suppressedRootThreat=0.000/0.000/0.000 "
    f"validRootThreat={healer[0]:.3f}/{healer[1]:.3f}/{healer[2]:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56u suppressed the accepted child Heal effect at OnEffectExecute without health/threat impact, then a fresh independent ScriptEffect root healed the same recipient with exact per-reference threat and no inherited suppression state." "$LOG_FILE" >/dev/null

f56v_line="$(grep -F '[PartyBotSimulator] F56v rejected child CheckCast then independent-root recovery:' "$LOG_FILE" | tail -n 1)"
for expected in "rejectedRootCastResult=255" "validRootCastResult=255" "targetRefs=2/2" "rejectedCallbacksComplete=1" "validCallbacksComplete=1" "rejectedRootNoImpact=1" "validRootIsolated=1" "referenceSetExact=1" "recipientRowsUnchanged=1" "threatParity=1" "finalReferenceSetExact=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56v_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56v rejected-child recovery assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56v_line" <<'PY'
import math
import re
import sys

line = sys.argv[1]
fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", line))

def fail(message):
    print(f"[PartyBotSimulator] F56v dynamic rejected-child recovery assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def required(name):
    value = fields.get(name)
    if value is None:
        fail(f"missing {name}")
    return value

try:
    health = [int(value) for value in required("targetHealth").split("/")]
    heal_gain = int(required("validRootHealGain"))
    rejected = [float(value) for value in required("rejectedRootThreatDelta").split("/")]
    healer = [float(value) for value in required("healerThreatDelta").split("/")]
    expected = float(required("expectedPerReference"))
    recipient = [float(value) for value in required("recipientThreatDelta").split("/")]
except (TypeError, ValueError):
    fail("malformed health/threat values")

if len(health) != 3 or health[0] != 1 or health[1] != 1:
    fail("rejected root changed recipient health or invalid initial state")
if heal_gain <= 0 or health[2] - health[1] != heal_gain:
    fail("independent successful root heal does not match Core HP delta")
if len(rejected) != 3 or not all(math.isfinite(v) and abs(v) <= 0.02 for v in rejected):
    fail("rejected child CheckCast produced healer threat")
if len(healer) != 3 or not math.isfinite(expected) or expected <= 0:
    fail("missing or invalid independent-root Core threat expectation")
for index, (actual, wanted) in enumerate(zip(healer, (expected, expected, 0.0))):
    if not math.isfinite(actual) or abs(actual - wanted) > 0.02:
        fail(f"valid root hostile[{index}] delta {actual:.3f} != expected {wanted:.3f}")
if len(recipient) != 2 or not all(math.isfinite(value) and abs(value) <= 0.02 for value in recipient):
    fail("recipient-side threat rows changed or were not fully reported")

print(
    "[PartyBotSimulator] PASS: F56v dynamic rejected-child recovery "
    f"validRootHeal={heal_gain} expectedPerReference={expected:.3f} "
    "rejectedRootThreat=0.000/0.000/0.000 "
    f"validRootThreat={healer[0]:.3f}/{healer[1]:.3f}/{healer[2]:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56v rejected the real Flash of Light child at OnCheckCast with no Heal/threat impact, then a fresh independent ScriptEffect root healed the same live recipient with exact per-reference threat and a complete callback chain." "$LOG_FILE" >/dev/null

f56f_line="$(grep -F '[PartyBotSimulator] F56f natural Player AuraScript proc:' "$LOG_FILE" | tail -n 1)"
for expected in "naturalPlayerCast=1" "rootSpell=19236" "castResult=255" "class=5" "rootCheck=2" "castEndCheck=1" "attackerCheck=1" "recipientCheck=1" "childCheck=0" "onProc=1" "childCast=1" "hostileRefCoverage=1" "allThreatRefsMatch=1" "noFlatThreat=1" "callbackParity=1" "threatParity=1" "noPendingRootCast=1" "actorAuraRestored=1" "scriptSlotRestored=1" "fixtureActorsRemoved=1"; do
    if [[ "$f56f_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56f natural Player AuraScript proc assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F56f used a real in-world Priest Player's non-triggered Desperate Prayer cast to generate the natural helpful heal-impact proc; the cast-end-only proc was rejected, Core ran one AuraScript attacker/recipient check pair and one triggered Lesser Heal child, both heal gains matched, every live hostile ThreatManager delta matched Core's full-reference heal-assist split, the root cast settled and all temporary aura/script/actor state was restored." "$LOG_FILE" >/dev/null


f56g_line="$(grep -F '[PartyBotSimulator] F56g AuraScript child-recipient fan-out:' "$LOG_FILE" | tail -n 1)"
for expected in "rootSpell=19236" "childSpell=2050" "onProc=1" "childCasts=2" "primaryRecipient=1" "secondaryRecipient=1" "primaryChildGain=" "secondaryChildGain=" "primaryRefs=" "primaryThreatParity=1" "secondaryRefs=3" "secondaryRefCoverage=1" "secondaryExpectedPerReference=" "secondaryCombinedExpected=" "secondaryThreatParity=1" "uniqueSecondaryRef=1" "uniqueSecondaryThreat=" "uniqueSecondaryExpected=" "uniqueSecondaryRefExcludedFromPrimary=1" "exactRecipientSet=1" "noFlatThreat=1" "cleanup=1"; do
    if [[ "$f56g_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56g child-recipient fan-out assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F56g extended the natural Player-cast AuraScript proc to a second distinct heal recipient; the two shared hostile references matched the combined primary and secondary Core assist-threat splits." "$LOG_FILE" >/dev/null

f56h_line="$(grep -F '[PartyBotSimulator] F56h secondary-only hostile-reference threat split:' "$LOG_FILE" | tail -n 1)"
for expected in "secondaryRefs=3" "sharedRefs=2" "secondaryUniqueRefs=1" "uniqueRefExcludedFromPrimary=1" "baselineClean=1" "uniqueOnlySecondary=1" "threatParity=1" "cleanup=1"; do
    if [[ "$f56h_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56h secondary-only threat split assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F56h proved a recipient-only hostile reference receives exactly the secondary triggered Heal's Core assist-threat share, while the two shared references receive the combined primary and secondary shares and the secondary-only hostile is absent from the primary recipient's set." "$LOG_FILE" >/dev/null

f56w_line="$(grep -F '[PartyBotSimulator] F56w natural AuraScript rejected-child recovery:' "$LOG_FILE" | tail -n 1)"
for expected in "rejectedRootCast=255" "rejectedChildCheck=1" "rejectedChildHealGain=0" "rejectedThreatParity=1" "recoveryRootCast=255" "recoveryChildCheck=1" "recoveryThreatParity=1" "procCallbacks=1" "rejectedSpellCallbacks=1" "recoverySpellCallbacks=1" "noPendingRoot=1" "auraRestored=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56w_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56w natural AuraScript rejected-child assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56w_line" <<'PY'
import math
import re
import sys

fields = {}
for token in sys.argv[1].split():
    if "=" in token:
        name, value = token.split("=", 1)
        fields[name] = value

def fail(message):
    print(f"[PartyBotSimulator] F56w dynamic natural AuraScript recovery assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

rejected_root = number("rejectedRootHealGain")
rejected_child = number("rejectedChildHealGain")
rejected_expected = number("rejectedExpected")
recovery_root = number("recoveryRootHealGain")
recovery_child = number("recoveryChildHealGain")
recovery_expected = number("recoveryExpected")

# Threat vectors are slash-separated fields; parse them independently.
for field, expected in (("rejectedThreat", rejected_expected), ("recoveryThreat", recovery_expected)):
    try:
        actual = [float(v) for v in fields[field].split("/")]
    except (KeyError, ValueError):
        fail(f"malformed {field}")
    if len(actual) != 2 or not all(math.isfinite(v) for v in actual):
        fail(f"invalid {field} vector")
    if not math.isclose(actual[0], expected, rel_tol=0.0, abs_tol=0.02) or not math.isclose(actual[1], expected, rel_tol=0.0, abs_tol=0.02):
        fail(f"{field} does not match Core per-reference expectation")

if rejected_root <= 0 or rejected_child != 0 or rejected_expected <= 0:
    fail("the rejected child applied healing or the parent-root baseline was invalid")
if recovery_root <= 0 or recovery_child <= 0 or recovery_expected <= 0:
    fail("the fresh independent root did not complete both heals")

print(
    "[PartyBotSimulator] PASS: F56w dynamic natural AuraScript child rejection/recovery "
    f"rejectedRootHeal={rejected_root:.0f} rejectedChildHeal=0 "
    f"recoveryRootHeal={recovery_root:.0f} recoveryChildHeal={recovery_child:.0f} "
    f"rejectedThreatPerReference={rejected_expected:.3f} "
    f"recoveryThreatPerReference={recovery_expected:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56w rejected the natural AuraScript-triggered Lesser Heal at Core SpellScript OnCheckCast with no child heal or child threat, then a fresh independent Player root/proc completed both Core heals with exact combined per-reference threat and restored all temporary state." "$LOG_FILE" >/dev/null


f56x_line="$(grep -F '[PartyBotSimulator] F56x natural AuraScript child effect suppression:' "$LOG_FILE" | tail -n 1)"
for expected in "suppressedRootCast=255" "suppressedChildCast=255" "suppressedChildHealGain=0" "suppressedEffect=1" "suppressedHit=0" "suppressedAfterHit=1" "suppressedFinish=1" "suppressedProcCallbacks=1" "suppressedSpellCallbacks=1" "recoveryRootCast=255" "recoveryChildCast=255" "recoveryHit=1" "recoveryAfterHit=1" "recoveryFinish=1" "recoveryProcCallbacks=1" "recoverySpellCallbacks=1" "noPendingRoot=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56x_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56x natural AuraScript effect-suppression assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56x_line" <<'PY'
import math
import sys

fields = {}
for token in sys.argv[1].split():
    if "=" in token:
        name, value = token.split("=", 1)
        fields[name] = value

def fail(message):
    print(f"[PartyBotSimulator] F56x dynamic natural AuraScript effect-suppression assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

suppressed_root = number("suppressedRootHealGain")
suppressed_child = number("suppressedChildHealGain")
suppressed_expected = number("suppressedExpected")
recovery_root = number("recoveryRootHealGain")
recovery_child = number("recoveryChildHealGain")
recovery_expected = number("recoveryExpected")
for field, expected in (("suppressedThreat", suppressed_expected), ("recoveryThreat", recovery_expected)):
    try:
        actual = [float(v) for v in fields[field].split("/")]
    except (KeyError, ValueError):
        fail(f"malformed {field}")
    if len(actual) != 2 or not all(math.isfinite(v) for v in actual):
        fail(f"invalid {field} vector")
    if expected <= 0 or any(abs(value - expected) > 0.02 for value in actual):
        fail(f"{field} does not match Core per-reference expectation")

if suppressed_root <= 0 or suppressed_child != 0:
    fail("the suppressed child changed HP or the root baseline was invalid")
if recovery_root <= 0 or recovery_child <= 0:
    fail("the fresh proc did not complete both independent Core heals")

print(
    "[PartyBotSimulator] PASS: F56x dynamic natural AuraScript child effect-suppression/recovery "
    f"suppressedRootHeal={suppressed_root:.0f} suppressedChildHeal=0 "
    f"recoveryRootHeal={recovery_root:.0f} recoveryChildHeal={recovery_child:.0f} "
    f"suppressedThreatPerReference={suppressed_expected:.3f} "
    f"recoveryThreatPerReference={recovery_expected:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56x let the natural Player AuraScript trigger its Lesser Heal child through CheckCast and the complete callback chain, suppressed only the child Heal effect at OnEffectExecute with exact root-only threat, then completed both heals on a fresh independent proc." "$LOG_FILE" >/dev/null

f56y_line="$(grep -F '[PartyBotSimulator] F56y sibling AuraScript child CheckCast isolation:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCast=255" "primaryChildCast=10" "secondaryChildCast=255" "primaryChildHeal=0" "secondaryRefs=4" "secondaryOnlyUnique=1" "procCallbacks=1" "spellCallbacks=1" "threatParity=1" "recipientRowsUnchanged=1" "pendingRoot=1" "cleanup=1"; do
    if [[ "$f56y_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56y sibling child isolation assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56y_line" <<'PY'
import math
import re
import sys

fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", sys.argv[1]))

def fail(message):
    print(f"[PartyBotSimulator] F56y dynamic sibling child isolation assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

primary_heal = number("primaryHeal")
primary_child_heal = number("primaryChildHeal")
secondary_child_heal = number("secondaryChildHeal")
primary_refs = number("primaryRefs")
secondary_refs = number("secondaryRefs")
primary_expected = number("primaryExpected")
secondary_expected = number("secondaryExpected")
shared = [number("sharedThreat0"), number("sharedThreat1")]
secondary_only = number("secondaryOnlyThreat")
recipient_delta = number("secondaryRecipientThreatDelta")

if primary_heal <= 0 or primary_child_heal != 0 or secondary_child_heal <= 0:
    fail("one sibling's failed CheckCast affected the other recipient's Heal outcome")
if primary_refs < 2 or secondary_refs != 4:
    fail("unexpected recipient hostile-reference cardinality")
if primary_expected <= 0 or secondary_expected <= 0:
    fail("missing positive Core per-reference threat estimate")
if any(abs(value - (primary_expected + secondary_expected)) > 0.02 for value in shared):
    fail("shared hostile threat does not equal the two recipient-local Heal shares")
if abs(secondary_only - secondary_expected) > 0.02:
    fail("secondary-only hostile received a non-recipient Heal share")
if abs(recipient_delta) > 0.02:
    fail("secondary recipient's own threat row changed")

print(
    "[PartyBotSimulator] PASS: F56y dynamic sibling isolation "
    f"primaryHeal={primary_heal:.0f} secondaryChildHeal={secondary_child_heal:.0f} "
    f"sharedThreat={shared[0]:.3f}/{shared[1]:.3f} "
    f"secondaryOnlyThreat={secondary_only:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56y rejected the first natural AuraScript child at CheckCast while the second sibling child still healed its independent recipient; only the successful sibling received its recipient-scoped Heal threat, shared hostile deltas matched both live recipient sets, and the secondary recipient's threat rows were unchanged." "$LOG_FILE" >/dev/null

f56z_line="$(grep -F '[PartyBotSimulator] F56z sibling success then CheckCast rejection isolation:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCast=255" "firstChildCast=255" "secondChildCast=10" "rejectedSecondChildHeal=0" "secondaryRefs=5" "procCallbacks=1" "spellCallbacks=1" "threatParity=1" "recipientRowsUnchanged=1" "pendingRoot=1" "cleanup=1"; do
    if [[ "$f56z_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56z sibling success/rejected-later assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56z_line" <<'PY'
import math
import re
import sys

fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", sys.argv[1]))

def fail(message):
    print(f"[PartyBotSimulator] F56z dynamic sibling success/rejection assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

root_heal = number("rootHeal")
first_child_heal = number("firstChildHeal")
rejected_second_heal = number("rejectedSecondChildHeal")
primary_refs = number("primaryRefs")
secondary_refs = number("secondaryRefs")
root_expected = number("rootExpected")
first_child_expected = number("firstChildExpected")
shared = [number("sharedThreat0"), number("sharedThreat1")]
secondary_only = number("secondaryOnlyThreat")
recipient_delta = number("secondaryRecipientThreatDelta")

if root_heal <= 0 or first_child_heal <= 0 or rejected_second_heal != 0:
    fail("the later rejected sibling erased or added Heal effects instead of preserving only the first child")
if primary_refs < 2 or secondary_refs != 5:
    fail("unexpected recipient hostile-reference cardinality")
if root_expected <= 0 or first_child_expected <= 0:
    fail("missing positive root/first-child Core threat shares")
if any(abs(value - (root_expected + first_child_expected)) > 0.02 for value in shared):
    fail("shared hostile threat does not retain both successful root and first-child Heal shares")
if abs(secondary_only) > 0.02:
    fail("rejected second child credited threat to its secondary-only hostile")
if abs(recipient_delta) > 0.02:
    fail("secondary recipient threat rows changed despite its child CheckCast rejection")

print(
    "[PartyBotSimulator] PASS: F56z dynamic sibling success/rejection isolation "
    f"rootHeal={root_heal:.0f} firstChildHeal={first_child_heal:.0f} rejectedSecondChildHeal=0 "
    f"sharedThreat={shared[0]:.3f}/{shared[1]:.3f} secondaryOnlyThreat={secondary_only:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56z completed the first AuraScript sibling child and retained its Heal/threat effects when the second sibling was rejected at CheckCast; the rejected sibling produced no Heal/threat and did not alter the secondary recipient's threat rows." "$LOG_FILE" >/dev/null

f56aa_line="$(grep -F '[PartyBotSimulator] F56aa sibling continuation after middle CheckCast rejection:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCast=255" "firstChildCast=255" "rejectedMiddleChildCast=10" "finalChildCast=255" "rejectedMiddleChildHeal=0" "secondaryRefs=5" "procCallbacks=1" "spellCallbacks=1" "threatParity=1" "recipientRowsUnchanged=1" "pendingRoot=1" "cleanup=1"; do
    if [[ "$f56aa_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56aa three-sibling continuation assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56aa_line" <<'PY'
import math
import re
import sys

fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", sys.argv[1]))

def fail(message):
    print(f"[PartyBotSimulator] F56aa dynamic three-sibling continuation assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

root_heal = number("rootHeal")
first_child_heal = number("firstChildHeal")
rejected_middle_heal = number("rejectedMiddleChildHeal")
final_child_heal = number("finalChildHeal")
primary_refs = number("primaryRefs")
secondary_refs = number("secondaryRefs")
root_expected = number("rootExpected")
first_child_expected = number("firstChildExpected")
final_child_expected = number("finalChildExpected")
shared = [number("sharedThreat0"), number("sharedThreat1")]
secondary_only = number("secondaryOnlyThreat")
recipient_delta = number("secondaryRecipientThreatDelta")

if root_heal <= 0 or first_child_heal <= 0 or rejected_middle_heal != 0 or final_child_heal <= 0:
    fail("the middle veto blocked a later sibling or produced a Heal itself")
if primary_refs < 2 or secondary_refs != 5:
    fail("unexpected recipient hostile-reference cardinality")
if min(root_expected, first_child_expected, final_child_expected) <= 0:
    fail("missing positive root/child Core per-reference threat expectations")
combined_shared = root_expected + first_child_expected + final_child_expected
if any(abs(value - combined_shared) > 0.02 for value in shared):
    fail("shared hostile threat does not equal all successful root/first/final child shares")
if abs(secondary_only - final_child_expected) > 0.02:
    fail("secondary-only hostile did not receive exactly the final successful child's share")
if abs(recipient_delta) > 0.02:
    fail("secondary recipient threat rows changed")
print(
    "[PartyBotSimulator] PASS: F56aa dynamic three-sibling continuation "
    f"rootHeal={root_heal:.0f} firstChildHeal={first_child_heal:.0f} "
    f"rejectedMiddleChildHeal=0 finalChildHeal={final_child_heal:.0f} "
    f"sharedThreat={shared[0]:.3f}/{shared[1]:.3f} "
    f"secondaryOnlyThreat={secondary_only:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56aa continued a natural AuraScript OnProc sibling sequence after its middle child was rejected at CheckCast; the first and third children both healed, the middle child had no effect, and all per-recipient threat rows matched only the successful casts." "$LOG_FILE" >/dev/null

f56ab_line="$(grep -F '[PartyBotSimulator] F56ab sibling continuation after middle OnEffectExecute suppression:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCast=255" "firstChildCast=255" "suppressedMiddleChildCast=255" "finalChildCast=255" "suppressedMiddleChildHeal=0" "secondaryOnlyUnique=1" "middleEffectSuppressed=1" "hitCount=2" "afterHitCount=3" "finishCount=3" "procCallbacks=1" "spellCallbacks=1" "threatParity=1" "recipientRowsUnchanged=1" "pendingRoot=1" "cleanup=1"; do
    if [[ "$f56ab_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56ab three-sibling continuation assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56ab_line" <<'PY'
import math
import re
import sys

fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", sys.argv[1]))

def fail(message):
    print(f"[PartyBotSimulator] F56ab dynamic three-sibling continuation assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

root_heal = number("rootHeal")
first_child_heal = number("firstChildHeal")
rejected_middle_heal = number("suppressedMiddleChildHeal")
final_child_heal = number("finalChildHeal")
primary_refs = number("primaryRefs")
secondary_refs = number("secondaryRefs")
root_expected = number("rootExpected")
first_child_expected = number("firstChildExpected")
final_child_expected = number("finalChildExpected")
shared = [number("sharedThreat0"), number("sharedThreat1")]
secondary_only = number("secondaryOnlyThreat")
recipient_delta = number("secondaryRecipientThreatDelta")

if root_heal <= 0 or first_child_heal <= 0 or rejected_middle_heal != 0 or final_child_heal <= 0:
    fail("the suppressed middle effect produced a Heal or blocked the later sibling")
if primary_refs < 2 or secondary_refs < 2:
    fail("unexpected recipient hostile-reference cardinality")
if min(root_expected, first_child_expected, final_child_expected) <= 0:
    fail("missing positive root/child Core per-reference threat expectations")
combined_shared = root_expected + first_child_expected + final_child_expected
if any(abs(value - combined_shared) > 0.02 for value in shared):
    fail("shared hostile threat does not equal all successful root/first/final child shares")
if abs(secondary_only - final_child_expected) > 0.02:
    fail("secondary-only hostile did not receive exactly the final successful child's share")
if abs(recipient_delta) > 0.02:
    fail("secondary recipient threat rows changed")
print(
    "[PartyBotSimulator] PASS: F56ab dynamic three-sibling continuation "
    f"rootHeal={root_heal:.0f} firstChildHeal={first_child_heal:.0f} "
    f"suppressedMiddleChildHeal=0 finalChildHeal={final_child_heal:.0f} "
    f"sharedThreat={shared[0]:.3f}/{shared[1]:.3f} "
    f"secondaryOnlyThreat={secondary_only:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56ab continued a natural AuraScript OnProc sibling sequence after the middle child passed CheckCast but its Heal effect was suppressed at OnEffectExecute; the third sibling still healed, only successful Heal effects contributed threat, and all three children completed the expected AfterHit/Finish callbacks." "$LOG_FILE" >/dev/null

f56ac_line="$(grep -F '[PartyBotSimulator] F56ac sibling suppression after recipient-reference contraction:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCast=255" "firstChildCast=255" "suppressedMiddleChildCast=255" "finalChildCast=255" "suppressedMiddleChildHeal=0" "referencesReady=1" "initialSecondaryRefs=" "finalSecondaryRefs=" "removedHostileHealerThreatDelta=0.000" "removedRecipientThreatBefore=" "removedRecipientThreatAfter=" "referenceRemoved=1" "middleEffectSuppressed=1" "hitCount=2" "afterHitCount=3" "finishCount=3" "procCallbacks=1" "spellCallbacks=1" "threatParity=1" "recipientRowsReconciled=1" "pendingRoot=1" "cleanup=1"; do
    if [[ "$f56ac_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56ac sibling suppression/reference contraction assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56ac_line" <<'PY'
import math
import re
import sys

fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", sys.argv[1]))

def fail(message):
    print(f"[PartyBotSimulator] F56ac dynamic suppression/reference assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

root_heal = number("rootHeal")
first_heal = number("firstChildHeal")
middle_heal = number("suppressedMiddleChildHeal")
final_heal = number("finalChildHeal")
primary_refs = number("primaryRefs")
initial_refs = number("initialSecondaryRefs")
final_refs = number("finalSecondaryRefs")
root_share = number("rootExpected")
first_share = number("firstChildExpected")
final_share = number("finalChildExpected")
shared = [number("sharedThreat0"), number("sharedThreat1")]
removed_healer_delta = number("removedHostileHealerThreatDelta")
recipient_before = number("removedRecipientThreatBefore")
recipient_after = number("removedRecipientThreatAfter")

if root_heal <= 0 or first_heal <= 0 or middle_heal != 0 or final_heal <= 0:
    fail("the suppressed middle child had a Heal or prevented the final sibling")
if primary_refs < 2 or initial_refs < 2 or final_refs != initial_refs - 1:
    fail("the recipient reference set did not contract exactly once")
if min(root_share, first_share, final_share) <= 0:
    fail("missing positive successful-effect threat shares")
combined = root_share + first_share + final_share
if any(abs(value - combined) > 0.02 for value in shared):
    fail("remaining shared references do not equal root+first+final shares")
if abs(removed_healer_delta) > 0.02:
    fail("removed hostile received healer threat from this proc sequence")
if recipient_before <= 0 or abs(recipient_after) > 0.02:
    fail("removed recipient-side ThreatManager row was not cleared")
print(
    "[PartyBotSimulator] PASS: F56ac dynamic combined-boundary "
    f"rootHeal={root_heal:.0f} firstChildHeal={first_heal:.0f} "
    f"suppressedMiddleChildHeal=0 finalChildHeal={final_heal:.0f} "
    f"refs={initial_refs:.0f}->{final_refs:.0f} "
    f"sharedThreat={shared[0]:.3f}/{shared[1]:.3f} "
    f"removedRecipientThreat={recipient_before:.3f}/0.000."
)
PY
grep -F "[PartyBotSimulator] PASS: F56ac contracted the exact secondary recipient's hostile-reference set inside the middle accepted sibling's OnEffectExecute before vetoing Heal; the final sibling still healed using the contracted set, the removed recipient row was cleared, and all remaining ThreatManager deltas matched only successful effects." "$LOG_FILE" >/dev/null

f56ad_line="$(grep -F '[PartyBotSimulator] F56ad four-child mixed-failure continuation:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCast=255" "firstChildCast=255" "rejectedSecondChildCast=" "suppressedThirdChildCast=255" "finalChildCast=255" "rejectedSecondChildHeal=0" "suppressedThirdChildHeal=0" "secondaryOnlyUnique=1" "rejectedCheck=1" "middleEffectSuppressed=1" "hitCount=2" "afterHitCount=3" "finishCount=3" "procCallbacks=1" "spellCallbacks=1" "threatParity=1" "recipientRowsUnchanged=1" "pendingRoot=1" "cleanup=1"; do
    if [[ "$f56ad_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56ad four-child mixed-failure assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56ad_line" <<'PY'
import math
import re
import sys

fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", sys.argv[1]))

def fail(message):
    print(f"[PartyBotSimulator] F56ad dynamic four-child mixed-failure assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

root_heal = number("rootHeal")
first_heal = number("firstChildHeal")
rejected_heal = number("rejectedSecondChildHeal")
suppressed_heal = number("suppressedThirdChildHeal")
final_heal = number("finalChildHeal")
rejected_cast = number("rejectedSecondChildCast")
primary_refs = number("primaryRefs")
secondary_refs = number("secondaryRefs")
root_share = number("rootExpected")
first_share = number("firstChildExpected")
final_share = number("finalChildExpected")
shared = [number("sharedThreat0"), number("sharedThreat1")]
secondary_only = number("secondaryOnlyThreat")
recipient_delta = number("secondaryRecipientThreatDelta")

if root_heal <= 0 or first_heal <= 0 or rejected_heal != 0 or suppressed_heal != 0 or final_heal <= 0:
    fail("rejected/suppressed children had a Heal or blocked the fourth sibling")
if rejected_cast == 255:
    fail("the second child was not rejected at CheckCast")
if primary_refs < 2 or secondary_refs < 2:
    fail("expected complete primary and secondary hostile-reference sets with at least two entries")
if fields.get("secondaryOnlyUnique") != "1":
    fail("expected the secondary recipient to own a hostile reference absent from the primary recipient")
if min(root_share, first_share, final_share) <= 0:
    fail("missing positive successful-effect threat shares")
combined_shared = root_share + first_share + final_share
if any(abs(value - combined_shared) > 0.02 for value in shared):
    fail("shared hostile threat does not equal root + first + fourth successful effects")
if abs(secondary_only - final_share) > 0.02:
    fail("secondary-only hostile did not receive exactly the fourth child's share")
if abs(recipient_delta) > 0.02:
    fail("secondary recipient threat rows changed")
print(
    "[PartyBotSimulator] PASS: F56ad dynamic four-child mixed-failure "
    f"rootHeal={root_heal:.0f} firstChildHeal={first_heal:.0f} "
    "rejectedSecondChildHeal=0 suppressedThirdChildHeal=0 "
    f"finalChildHeal={final_heal:.0f} sharedThreat={shared[0]:.3f}/{shared[1]:.3f} "
    f"secondaryOnlyThreat={secondary_only:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56ad ran four natural AuraScript sibling attempts: the second was rejected at CheckCast, the third passed CheckCast but its Heal effect was suppressed at OnEffectExecute, and the fourth still healed; only successful child effects contributed recipient-scoped threat, with exact callback and cleanup parity." "$LOG_FILE" >/dev/null

f56ae_line="$(grep -F '[PartyBotSimulator] F56ae sibling target-invalidation continuation:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCast=255" "firstChildCast=255" "secondChildCast=255" "invalidatedChildCast=255" "finalChildCast=255" "invalidatedChildHeal=0" "secondaryRefs=3" "secondaryOnlyUnique=1" "finalPrimaryRefs=" "invalidatedCount=1" "targetInvalidated=1" "procCallbacks=1" "spellCallbacks=1" "threatParity=1" "pendingRoot=1" "cleanup=1"; do
    if [[ "$f56ae_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56ae sibling target-invalidation assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56ae_line" <<'PY'
import math
import re
import sys

fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", sys.argv[1]))

def fail(message):
    print(f"[PartyBotSimulator] F56ae dynamic target-invalidation assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

root_heal = number("rootHeal")
first_heal = number("firstChildHeal")
second_heal = number("secondChildHeal")
invalidated_heal = number("invalidatedChildHeal")
final_heal = number("finalChildHeal")
root_share = number("rootExpected")
first_share = number("firstChildExpected")
second_share = number("secondChildExpected")
final_share = number("finalChildExpected")
primary_refs = number("primaryRefs")
final_primary_refs = number("finalPrimaryRefs")
secondary_refs = number("secondaryRefs")
shared = [number("sharedThreat0"), number("sharedThreat1")]
secondary_only = number("secondaryOnlyThreat")

if min(root_heal, first_heal, second_heal, final_heal) <= 0 or invalidated_heal != 0:
    fail("the invalidated third sibling applied a Heal or blocked a later successful sibling")
if primary_refs < 2 or secondary_refs != 3 or final_primary_refs != primary_refs + 1:
    fail("expected the secondary Heal to add exactly its secondary-only hostile to the healer's live reference set")
if fields.get("secondaryOnlyUnique") != "1":
    fail("the secondary-only hostile identity was not unique to the secondary recipient")
if min(root_share, first_share, second_share, final_share) <= 0:
    fail("missing positive Core-derived threat shares for successful Heal effects")
expected_shared = root_share + first_share + second_share + final_share
if any(abs(value - expected_shared) > 0.02 for value in shared):
    fail("shared hostile threat did not equal all successful root and sibling effects")
if abs(secondary_only - (second_share + final_share)) > 0.02:
    fail("the secondary-only hostile did not receive the earlier secondary share plus the final Heal share after joining the healer's live reference set")
print(
    "[PartyBotSimulator] PASS: F56ae dynamic sibling invalidation "
    f"root/first/second/invalidated/final={root_heal:.0f}/{first_heal:.0f}/{second_heal:.0f}/{invalidated_heal:.0f}/{final_heal:.0f} "
    f"sharedThreat={shared[0]:.3f}/{shared[1]:.3f} secondaryOnlyThreat={secondary_only:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56ae invalidated the third sibling's recipient after CheckCast accepted, preserved the preceding successful child Heal, and accounted for the secondary Heal's expansion of the healer's live threat-reference set before checking the fourth sibling." "$LOG_FILE" >/dev/null

f56af_line="$(grep -F '[PartyBotSimulator] F56af effect-time hostile-reference expansion:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "factory=1" "init=1" "check=1" "acceptedCheck=1" "rejectedCheck=0" "start=1" "effect0=1" "addedOnEffect=1" "hit=1" "afterHit=1" "finish=1" "initialRecipientRefs=1" "finalRecipientRefs=2" "callbacksOrdered=1" "threatParity=1" "noCrossRecipientThreat=1" "pendingRoot=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56af_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56af effect-time expansion assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56af_line" <<'PY'
import math
import re
import sys

fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", sys.argv[1]))

def fail(message):
    print(f"[PartyBotSimulator] F56af effect-time expansion assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

gain = number("decoyHealGain")
initial_refs = number("initialRecipientRefs")
final_refs = number("finalRecipientRefs")
expected = number("expectedPerReference")
healer = [number("healerThreatDelta0"), number("healerThreatDelta1"), number("healerThreatDelta2")]
recipient = [number("recipientThreatDelta0"), number("recipientThreatDelta2")]
added_recipient_threat = number("addedRecipientThreat")
control = [number("controlRecipientThreatDelta0"), number("controlRecipientThreatDelta1")]
if gain <= 0 or initial_refs != 1 or final_refs != 2:
    fail("the child did not transition from one exact hostile reference to two")
if expected <= 0:
    fail("missing positive Core-derived per-reference threat share")
if abs(healer[0] - expected) > 0.02 or abs(healer[2] - expected) > 0.02 or abs(healer[1]) > 0.02:
    fail("Core heal-assist threat did not use the updated two-reference set")
if abs(added_recipient_threat - 100.0) > 0.02 or abs(recipient[0]) > 0.02 or abs(recipient[1] - added_recipient_threat) > 0.02:
    fail("the new target reference row was not the only recipient ThreatManager change")
if any(abs(value) > 0.02 for value in control):
    fail("the independent control recipient received threat")
print(
    "[PartyBotSimulator] PASS: F56af effect-time expansion "
    f"heal={gain:.0f} refs={initial_refs:.0f}->{final_refs:.0f} "
    f"sharedThreat={healer[0]:.3f}/{healer[2]:.3f} expected={expected:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56af added the third live hostile reference inside the accepted child OnEffectExecute callback immediately before Core Heal dispatch; actual heal-assist threat was split over the updated two-reference set." "$LOG_FILE" >/dev/null


f56ag_line="$(grep -F '[PartyBotSimulator] F56ag effect-time multi-reference expansion:' "$LOG_FILE" | tail -n 1)"
for expected in "rootCastResult=255" "factory=1" "init=1" "check=1" "acceptedCheck=1" "rejectedCheck=0" "start=1" "onCast=1" "effect=1" "effect0=1" "addedOnEffect=1" "addedSecondOnEffect=1" "hit=1" "afterHit=1" "finish=1" "initialRecipientRefs=1" "finalRecipientRefs=3" "priorExpansionRetired=1" "initialSetExact=1" "finalSetExact=1" "callbacksOrdered=1" "threatParity=1" "noCrossRecipientThreat=1" "pendingRoot=1" "refsCleaned=1" "scriptSlotRestored=1" "cleanup=1"; do
    if [[ "$f56ag_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F56ag multi-reference expansion assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
python3 - "$f56ag_line" <<'PY'
import math
import re
import sys

fields = dict(re.findall(r"([A-Za-z][A-Za-z0-9]*)=([^\s]+)", sys.argv[1]))

def fail(message):
    print(f"[PartyBotSimulator] F56ag dynamic multi-reference expansion assertion failed: {message}.", file=sys.stderr)
    raise SystemExit(1)

def number(name):
    try:
        value = float(fields[name])
    except (KeyError, TypeError, ValueError):
        fail(f"missing or malformed {name}")
    if not math.isfinite(value):
        fail(f"non-finite {name}")
    return value

gain = number("decoyHealGain")
initial_refs = number("initialRecipientRefs")
final_refs = number("finalRecipientRefs")
expected = number("expectedPerReference")
healer = [number("healerThreatDelta0"), number("healerThreatDelta1"), number("healerThreatDelta2")]
recipient_before = [number("recipientThreatBefore0"), number("recipientThreatBefore1"), number("recipientThreatBefore2")]
recipient_delta = [number("recipientThreatDelta0"), number("recipientThreatDelta1"), number("recipientThreatDelta2")]
added = [number("addedRecipientThreat1"), number("addedRecipientThreat2")]
removed_after = [number("removedRecipientThreatAfter1"), number("removedRecipientThreatAfter2")]
control = [number("controlRecipientThreatDelta0"), number("controlRecipientThreatDelta1"), number("controlRecipientThreatDelta2")]
if gain <= 0 or initial_refs != 1 or final_refs != 3:
    fail("the ScriptEffect child did not expand one exact hostile reference to three")
if expected <= 0 or any(abs(value - expected) > 0.02 for value in healer):
    fail("Core heal-assist threat was not divided equally over the three live references")
if recipient_before[0] <= 0 or abs(recipient_before[1]) > 0.02 or abs(recipient_before[2]) > 0.02:
    fail("the pre-callback recipient ThreatManager rows were not the exact one-reference baseline")
if abs(recipient_delta[0]) > 0.02 or any(abs(value - 100.0) > 0.02 for value in recipient_delta[1:]):
    fail("the two newly added reference rows did not have the exact expected recipient threat")
if any(abs(value - 100.0) > 0.02 for value in added):
    fail("the two OnEffectExecute reference additions did not create their exact threat rows")
if any(abs(value) > 0.02 for value in removed_after):
    fail("fixture cleanup left a recipient row on either newly added hostile")
if any(abs(value) > 0.02 for value in control):
    fail("the independent control recipient received threat")
print(
    "[PartyBotSimulator] PASS: F56ag dynamic multi-reference expansion "
    f"heal={gain:.0f} refs={initial_refs:.0f}->{final_refs:.0f} "
    f"perReference={expected:.3f} threeHostiles={healer[0]:.3f}/{healer[1]:.3f}/{healer[2]:.3f}."
)
PY
grep -F "[PartyBotSimulator] PASS: F56ag added two distinct hostile references inside one accepted ScriptEffect child OnEffectExecute callback; Core split the real Heal-assist threat over all three live references, and both new recipient rows were retired before the next fixture." "$LOG_FILE" >/dev/null

f58e_line="$(grep -F '[PartyBotSimulator] F58e natural melee:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f58e_line" ]]; then
    echo "[PartyBotSimulator] F58e natural melee outcome summary was not found." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in "armor=1" "playerReady=1"; do
    if [[ "$f58e_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F58e natural melee assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
for field in normal crit block crushing glancing appliedHits hpLoss; do
    value="$(printf '%s\\n' "$f58e_line" | grep -Eo "(^|[[:space:]])${field}=[0-9]+" | tail -n 1 | cut -d= -f2)"
    if [[ ! "$value" =~ ^[0-9]+$ ]] || (( value <= 0 )); then
        echo "[PartyBotSimulator] F58e did not observe a positive ${field} sample/value." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F58e exercised actual Vanilla CalculateMeleeDamage attack rolls for equal-level melee, armor changes, Creature Block/Crit, higher-level Creature Crushing, and Player Glancing; landed Creature results also went through DealMeleeDamage and changed target health. No CleanDamage was injected and no production forecast was changed." "$LOG_FILE" >/dev/null

f58f_line="$(grep -F '[PartyBotSimulator] F58f spell-direct observation:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f58f_line" ]]; then
    echo "[PartyBotSimulator] F58f spell-direct observation summary was not found." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in "castResult=255" "spellId=25307" "damageType=1" "matched=1" "spellMitigationKnown=1" "physicalMitigationKnown=0" "coordinator=1" "cleanup=1" "weakenedSoulBefore=0" "weakenedSoulRestored=1"; do
    if [[ "$f58f_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F58f spell-direct observation assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! printf '%s\n' "$f58f_line" | grep -Eq 'hpLoss=[1-9][0-9]*'; then
    echo "[PartyBotSimulator] F58f did not observe positive HP loss." | tee -a "$LOG_FILE"
    exit 1
fi
if ! printf '%s\n' "$f58f_line" | grep -Eq 'absorbed=[1-9][0-9]*'; then
    echo "[PartyBotSimulator] F58f did not observe positive spell absorb." | tee -a "$LOG_FILE"
    exit 1
fi
grep -F "[PartyBotSimulator] PASS: F58f used a real Core Shadow Bolt direct-damage cast against a grouped Player, recorded the actual HP delta and spell-specific absorb/resist evidence, kept physical mitigation unknown, and left F58d melee-only." "$LOG_FILE" >/dev/null

f58g_line="$(grep -F '[PartyBotSimulator] F58g periodic damage observation:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f58g_line" ]]; then
    echo "[PartyBotSimulator] F58g periodic-damage observation summary was not found." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in "spellId=10894" "ticksBefore=0" "ticksAfter=2" "events=2" "historyComplete=1" "cleanup=1" "weakenedSoulBefore=0" "weakenedSoulRestored=1"; do
    if [[ "$f58g_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F58g periodic-damage assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
for field in hpLoss absorbed periodMs; do
    value="$(printf '%s\n' "$f58g_line" | grep -Eo "(^|[[:space:]])${field}=[0-9]+" | tail -n 1 | cut -d= -f2)"
    if [[ ! "$value" =~ ^[0-9]+$ ]] || (( value <= 0 )); then
        echo "[PartyBotSimulator] F58g did not report a positive ${field}." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F58g observed two natural Core Shadow Word: Pain DOT ticks with exact caster/target/spell/shard attribution, real Aura tick-counter and timer progression, distinct period-spaced timestamps, actual HP loss and captured periodic absorb/resist; scripted, refreshed and overlapping applications remain fail-closed." "$LOG_FILE" >/dev/null

f58q_line="$(grep -F '[PartyBotSimulator] F58q natural SW:P refresh:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f58q_line" ]]; then
    echo "[PartyBotSimulator] F58q refresh summary was not found." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in "encounter=1" "initialCast=1" "initialAura=1" "naturalTick=1" "refreshCast=1" "sameAura=1" "applyTimeAdvanced=1" "tickReset=1" "timerReset=1" "durationExtended=1" "eventHistoryComplete=1" "events=1" "refreshRejected=1" "rejectionReason=11" "noPartial=1" "alwaysHit=1" "spellRowRestored=1" "cleanup=1"; do
    if [[ "$f58q_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F58q refresh assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
for field in tickHpLoss tickEventDamage; do
    value="$(printf '%s\n' "$f58q_line" | grep -Eo "(^|[[:space:]])${field}=[0-9]+" | tail -n 1 | cut -d= -f2)"
    if [[ ! "$value" =~ ^[0-9]+$ ]] || (( value <= 0 )); then
        echo "[PartyBotSimulator] F58q did not report a positive ${field}." | tee -a "$LOG_FILE"
        exit 1
    fi
done
grep -F "[PartyBotSimulator] PASS: F58q observed a same-caster SW:P reapplication refreshing the existing Core Aura, resetting its periodic tick/timer and duration, and rejecting the mixed window as RefreshedDuringWindow with no partial observation output." "$LOG_FILE" >/dev/null

f63a_line="$(grep -F '[PartyBotSimulator] F63a Warrior Last Stand Engine action:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f63a_line" ]]; then
    echo "[PartyBotSimulator] F63a Warrior Last Stand outcome summary was not found." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in "snapshotValid=1" "profileValid=1" "actionRegistered=1" "tankAttackStopped=1" "combatPreserved=1" "candidateSelected=1" "staleRejected=1" "staleReason=warrior_last_stand_live_health_above_threshold" "staleNoSideEffect=1" "castAccepted=1" "auraApplied=1" "healthIncreased=1" "threatPreserved=1" "victimPreserved=1" "cleanup=1"; do
    if [[ "$f63a_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F63a Last Stand assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F63a stopped the Tank's unrelated auto-attack while preserving combat and the hostile's victim, selected the real Warrior Last Stand action below 20% health, rejected a stale candidate after live health recovered without side effects, then applied Core's self-health Aura without changing threat or victim state." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F63a Last Stand PASS marker did not match the required literal sentence." | tee -a "$LOG_FILE"
    grep -F "[PartyBotSimulator] PASS: F63a" "$LOG_FILE" | tail -n 1 | sed 's/^/[PartyBotSimulator] Observed F63a marker: /' | tee -a "$LOG_FILE"
    exit 1
fi

f63b1_line="$(grep -F '[PartyBotSimulator] F63b1 Warrior Shield Block snapshot/profile audit:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f63b1_line" ]]; then
    echo "[PartyBotSimulator] F63b1 Shield Block profile audit summary was not found." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in "spellResolved=1" "snapshotRow=1" "profileValid=1" "powerType=1" "powerCostMatches=1" "readyMatches=1" "gcdMatches=1" "shieldStateMatches=1" "auraActive=0" "auraStateMatches=1" "effect=6" "aura=51" "value=75" "targetA=1" "targetB=0" "durationMs=5000" "cooldownMs=5000" "procChance=100" "procCharges=1" "hostileClosure=1" "threatPreserved=1" "victimPreserved=1" "noCast=1" "cleanup=1"; do
    if [[ "$f63b1_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F63b1 Shield Block assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F63b1 resolved Warrior Shield Block 2565 through the spellbook rank resolver, captured its exact caster-self +75% Block Aura profile and live readiness/equipment/Aura state in the immutable Tank snapshot, and made no cast or threat/victim mutation." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F63b1 Shield Block PASS marker did not match the required literal sentence." | tee -a "$LOG_FILE"
    grep -F "[PartyBotSimulator] PASS: F63b1" "$LOG_FILE" | tail -n 1 | sed 's/^/[PartyBotSimulator] Observed F63b1 marker: /' | tee -a "$LOG_FILE"
    exit 1
fi

f63b2_line="$(grep -F '[PartyBotSimulator] F63b2 Warrior Shield Block Engine action:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f63b2_line" ]]; then echo "[PartyBotSimulator] F63b2 summary missing." | tee -a "$LOG_FILE"; exit 1; fi
for expected in "shieldEquipped=1" "defensiveStance=1" "snapshotValid=1" "candidateSelected=1" "gcdInjected=1" "staleRejected=1" "staleReason=warrior_shield_block_gcd_active" "staleNoSideEffect=1" "refreshedCandidateSelected=1" "castAccepted=1" "auraApplied=1" "defensiveEffectApplied=1" "threatPreserved=1" "victimPreserved=1" "cleanup=1"; do
    if [[ "$f63b2_line" != *"$expected"* ]]; then echo "[PartyBotSimulator] F63b2 assertion missing $expected." | tee -a "$LOG_FILE"; exit 1; fi
done
if [[ "$f63b2_line" != *"modifierBefore=0 modifierAfter=75"* ]]; then
    echo "[PartyBotSimulator] F63b2 did not observe exact +75 Block modifier." | tee -a "$LOG_FILE"; exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F63b2 selected Shield Block through the Engine, rejected a live GCD race without casting or changing threat/victim, then applied Core's real caster-self +75% Block Aura with a shield equipped in Defensive Stance and cleaned up." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F63b2 PASS marker mismatch." | tee -a "$LOG_FILE"; exit 1
fi

f63b3_line="$(grep -F '[PartyBotSimulator] F63b3 Warrior Shield Wall Engine action:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f63b3_line" ]]; then echo "[PartyBotSimulator] F63b3 summary missing." | tee -a "$LOG_FILE"; exit 1; fi
for expected in "incomingAttacker=1" "snapshotValid=1" "candidateSelected=1" "gcdInjected=1" "staleRejected=1" "staleReason=warrior_shield_wall_gcd_active" "staleNoSideEffect=1" "refreshedCandidateSelected=1" "castAccepted=1" "auraApplied=1" "damageReductionApplied=1" "threatPreserved=1" "victimPreserved=1" "cleanup=1"; do
    if [[ "$f63b3_line" != *"$expected"* ]]; then echo "[PartyBotSimulator] F63b3 assertion missing $expected." | tee -a "$LOG_FILE"; exit 1; fi
done
modifier_before="$(sed -n 's/.*modifierBefore=\(-*[0-9][0-9]*\).*/\1/p' <<< "$f63b3_line")"
modifier_after="$(sed -n 's/.*modifierAfter=\(-*[0-9][0-9]*\).*/\1/p' <<< "$f63b3_line")"
if [[ -z "$modifier_before" || -z "$modifier_after" ]] ||
   (( modifier_after - modifier_before != -75 )); then
    echo "[PartyBotSimulator] F63b3 expected damage-taken modifier delta -75; observed before=${modifier_before:-missing} after=${modifier_after:-missing}." | tee -a "$LOG_FILE"; exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F63b3 selected Shield Wall for a Tank below 40% health with a live hostile attacking it, rejected a stale GCD without side effects, then applied Core's real caster-self -75% damage-taken Aura while preserving threat/victim and cleaning up." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F63b3 PASS marker mismatch." | tee -a "$LOG_FILE";
    grep -F "[PartyBotSimulator] PASS: F63b3" "$LOG_FILE" | tail -n 1 | sed 's/^/[PartyBotSimulator] Observed F63b3 marker: /' | tee -a "$LOG_FILE";
    exit 1
fi

f63b4_line="$(grep -F '[PartyBotSimulator] F63b4 Shield Wall Core melee damage:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f63b4_line" ]]; then
    echo "[PartyBotSimulator] F63b4 Core melee damage summary missing." | tee -a "$LOG_FILE"; exit 1
fi
for expected in "attackerLevel=60" "attackerMin=100.0" "attackerMax=100.0" "targetArmorZero=1"; do
    if [[ "$f63b4_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F63b4 sample setup missing $expected." | tee -a "$LOG_FILE"; exit 1
    fi
done
baseline_samples="$(sed -n 's/.*baselinePositiveSamples=\([0-9][0-9]*\).*/\1/p' <<< "$f63b4_line")"
shield_wall_samples="$(sed -n 's/.*shieldWallPositiveSamples=\([0-9][0-9]*\).*/\1/p' <<< "$f63b4_line")"
baseline_non_normal="$(sed -n 's/.*baselineNonNormal=\([0-9][0-9]*\).*/\1/p' <<< "$f63b4_line")"
shield_wall_non_normal="$(sed -n 's/.*shieldWallNonNormal=\([0-9][0-9]*\).*/\1/p' <<< "$f63b4_line")"
damage_ratio="$(sed -n 's/.*damageRatio=\([0-9.][0-9.]*\).*/\1/p' <<< "$f63b4_line")"
if [[ "$f63b4_line" != *"measured=1"* ]] ||
   [[ -z "$baseline_samples" || -z "$shield_wall_samples" ||
      -z "$baseline_non_normal" || -z "$shield_wall_non_normal" ||
      -z "$damage_ratio" ]] ||
   (( baseline_samples < 32 || shield_wall_samples < 32 )) ||
   ! awk -v ratio="$damage_ratio" 'BEGIN { exit !(ratio > 0.10 && ratio < 0.35) }'; then
    echo "[PartyBotSimulator] F63b4 damage comparison outside bounds: baselinePositiveSamples=${baseline_samples:-missing} shieldWallPositiveSamples=${shield_wall_samples:-missing} baselineNonNormal=${baseline_non_normal:-missing} shieldWallNonNormal=${shield_wall_non_normal:-missing} ratio=${damage_ratio:-missing}." | tee -a "$LOG_FILE"; exit 1
fi
if ! grep -Fq "[PartyBotSimulator] PASS: F63b4 measured lower positive post-mitigation damage across Core's full Unit::CalculateMeleeDamage attack table from the same live hostile after Shield Wall, with at least 32 damaging samples on each side and a post/pre damage ratio between 0.10 and 0.35." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F63b4 PASS marker mismatch." | tee -a "$LOG_FILE";
    grep -F "[PartyBotSimulator] PASS: F63b4" "$LOG_FILE" | tail -n 1 | sed 's/^/[PartyBotSimulator] Observed F63b4 marker: /' | tee -a "$LOG_FILE";
    exit 1
fi



f64b_line="$(grep -F '[PartyBotSimulator] F64b Tank/DPS lease arbitration:' "$LOG_FILE" | tail -n 1)"
if [[ -z "$f64b_line" ]]; then
    echo "[PartyBotSimulator] F64b Tank/DPS lease-arbitration summary missing." | tee -a "$LOG_FILE"
    exit 1
fi
for expected in \
    "obsoleteActorsCleaned=1" "secondTankInstalled=1" "snapshotValid=1" \
    "encounterStarted=1" "primaryLease=1" "firstTankPeel=1" \
    "secondTankSplit=1" "distinctOwners=1" "firstSelection=1" \
    "secondSelection=1" "staleAttackCandidate=1" "staleAttackRejected=1" \
    "staleNoSideEffect=1" "secondTankAttack=1" "dpsMainTank=1" \
    "dpsSplitExcluded=1" "secondTankRestored=1" "cleanup=1"; do
    if [[ "$f64b_line" != *"$expected"* ]]; then
        echo "[PartyBotSimulator] F64b lease-arbitration assertion missing $expected." | tee -a "$LOG_FILE"
        exit 1
    fi
done
if ! grep -Fq "[PartyBotSimulator] PASS: F64b used a real five-Player Core Group with a Main Tank primary, healer peel and secondary Main-Tank add; two Tank bots acquired distinct leases, the old Tank Attack candidate was rejected after lease transfer without side effects, the second Tank attacked its leased SplitAdd, and DPS selected the Main Tank primary without proposing that SplitAdd." "$LOG_FILE"; then
    echo "[PartyBotSimulator] F64b Core-backed lease-arbitration PASS marker missing." | tee -a "$LOG_FILE"
    exit 1
fi

echo "[PartyBotSimulator] Runtime PASS: Phase 4 Group/Raid-wide candidate production and global arbitration (20/40-member four-Map mixed Bot/Human sourcing, deterministic exclusive owners, one process-wide authority, transfer/rebind fencing, Partial fail-closed cancellation, Complete recovery and Group teardown retirement), Phase 5a addressed Bot receipt/preflight (real Bot PartyBotAI, exact-owner receipt, wrong-owner rejection, owning-Map InFlight acknowledgement, transfer cancellation and stale-binding rejection), Phase 5b bounded owner lifecycle (owning-Map stale pre-Start rejection, InFlight lease renewal/expiry, late-terminal fencing, target-only reacquisition, 40-to-39-to-40 membership retirement/stale-generation fencing/rejoin, Core target-death Succeeded/victim-drift Interrupted and exact terminal replay, plus real owner receipt/InFlight/Core Succeeded/replay at 5/20/40 members through one Group authority), and Phase 5c real Core action/result correlation (Succeeded, victim-drift Interrupted and prepare-time Failed; exact ActionId/target/spell and AssignmentId/Generation binding; Duplicate replay and wrong-ActionId rejection; finished SpellEvent retirement; no side effects; InFlight assignment preserved), 7C.6d owning-Map Heal receipt/preflight (exact Bot owner and recipient, transient preflight deferral, InFlight acknowledgement without a Core cast or Mana/health side effects), 7C.6f real Group-wide additive Heal producer allocation on a 40-member/four-Map Raid (two owners/slots for one recipient, one real Core Heal and second slot preserved), 7C.6g second genuine Group-wide Heal execution (independent ActionId/AssignmentId/Generation Succeeded terminal, cross-owner terminal rejection, first assignment preserved), 7C.6h 20-member/four-Map two-owner Heal overlap, 7C.6i real Group Heal Core Failed/Interrupted terminals (post-dispatch CheckPower failure and Core InterruptSpell, exact ActionId/AssignmentId/Generation, replay/wrong-action fencing and SpellEvent reaping), 7C.6j same-GUID Bot rebind with delayed old Heal terminal and successor-assignment preservation (one Group authority, two distinct slots, two genuine Root Core Heals, independent ActionId/AssignmentId/Generation Succeeded terminals, cross-owner rejection and assignment preservation), Core map and Group/Raid-wide observation reduction/publication after Map fan-out (20/40-member four-Map aggregation, identical Group-wide epoch in all Map-local PartySnapshots and DecisionContexts, exact owner validation, transfer/rebind, Partial/Unknown stale expiry and recovery) plus Phase 2c Map-owned live collector (complete roster capture, field parity, detach Partial/tombstone, fresh binding republish and stale-writer rejection), Creature updates, Core-applied direct/periodic-damage, explicit damage-interleaved healing projection, triggered caster/recipient child-heal and per-hostile threat parity, periodic-healing-assist, periodic-power-assist, periodic-mana-leech and composite periodic-life-leech threat-impact parity, threat switching, Engine attack, triggered spell healing, Player non-triggered spell completion, Engine-selected item-backed self-utility action and stale-inventory race rejection, single-/multi-slot Core item-use aggregation, stack-count consumable and item-as-reagent mutations, per-child Spell correlation and independent charge mutations, simulator Map/GUID exact Map/instance preflight, Core point movement, native FollowMovementGenerator tracking, Player follow pause/resume around a non-triggered cast, follow retarget/recovery after leader handoff and target removal, Player heal range/resource/LOS rejection, movement refusal under CAN_NOT_MOVE/POSSESSED, combined real five-Player Core Group roster/cache snapshot, multi-add healer-threat and Core threat projection, repeated F61b three-add Tank target churn, F61c stale-target removal before attack, Tank/Healer death-reference cleanup, F62c Core-backed Shadow Warrior Taunt diagnostic/read-only/live-range-revalidation coverage, PartyBotAI encounter-correlated death/resurrection trace records, party-wide trace-budget overflow/one-shot marker, sampled non-PlayerBots health/death/resurrection events, server-shutdown encounter flush, source-map final-bot departure closure, source-to-destination dungeon-map transfer and destination shard recreation, F67a Group/Raid cross-Map partition publication, five-second stale expiry and fresh epoch continuation, real Map destruction/recreation and cleanup, five-Player party-wipe/resurrection recovery, NewEngine ghost self-resurrection and formation recovery, sampled trigger activation/cadence and originating-trigger candidate correlation, Engine action ID propagation through PartyBotAI and Core Spell prepare/finish terminal, multi-add retarget recovery, non-victim/offline HostileRefManager threat discovery, movement-driven Player cast interruption and actor cleanup, F54i same-millisecond Core Heal/Damage fail-closed, F54j caster damage pushback plus refreshed snapshot/interruption invalidation, F54k random HoT tick bounds, F54l school-aware absorb matching, F54m bounded four-cast child-chain depth/loop protection and four-spell per-hostile threat parity, F54n instant self-target direct-heal whole-action threat bounds plus active-proc/cast-time/AoE fail-closed gates, F54o owning-Map Bot preflight plus ordinary Core self-heal, F54p native Core cooldown/GCD boundary, F57a ordinary Core timed-Heal lifecycle with Bot forecast Unknown and native Interrupted terminal, F54q ordinary Core timed-cast interruption, F54r ordinary-Core timed-cast recipient re-resolution and F54s removed-Group-recipient rejection, F54t out-of-World target cancellation, F54u live cross-Map target cancellation, F54g target-trigger fan-out plus F54h nested child/grandchild chain, F56f natural Player-cast AuraScript proc generation, F56g exact two-recipient AuraScript child-heal threat fan-out, F56h secondary-only hostile-reference threat split, F56i Flash of Light ScriptEffect exact-recipient isolation, F56j ScriptEffect child CheckCast veto with no effects, F56k inverse recipient/reference threat split, F56l real Flash of Light child OnEffectExecute veto with the OnHit/OnAfterHit/finish callback chain preserved and no Heal/threat side effects, F56m inverse-recipient child CheckCast rejection before callbacks with all HP/threat state preserved, F56n successful Flash of Light child callback completion and exact one-reference heal-assist attribution, F56o child-target death after accepted CheckCast with no heal/threat side effects, F56p live hostile-reference expansion after accepted CheckCast with exact two-reference heal-assist parity, F55s cross-Map human Group target transfer with cross-owner HealReservation reconciliation and unrelated-row preservation, F58e natural Vanilla CalculateMeleeDamage attack outcomes/armor mitigation with Core-applied landed damage, F58f spell-direct absorb/resist observation F58g periodic-damage Aura tick attribution/cadence/mitigation, and F58q natural SW:P refresh/reapplication fail-closed validation." | tee -a "$LOG_FILE"
