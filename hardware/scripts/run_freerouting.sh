#!/bin/sh
# The only supported way to run Freerouting for this project.
#
# Freerouting 2.6.0 contacts the internet on every start: a version check to api.github.com that
# cannot be switched off, and analytics (api.freerouting.app, api.segment.io) unless disabled in
# its settings. This wrapper therefore
#   1. refuses to start unless the macOS sandbox profile no-network.sb really blocks network access
#      (it tests that first with curl), and
#   2. runs Freerouting headless inside that sandbox, with analytics and telemetry switched off.
#
# Usage: hardware/scripts/run_freerouting.sh <in.dsn> <out.ses> [max_passes]
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
JAR="$HERE/../tools/freerouting/freerouting-2.6.0.jar"
PROFILE="$HERE/no-network.sb"
EXPECTED_SHA256="a2929fe37767a71d119f52ac99a1615a9aa2b0538742fa514ddafd72a7785729"

[ $# -ge 2 ] || { echo "usage: $0 <in.dsn> <out.ses> [max_passes]" >&2; exit 2; }
IN="$1"; OUT="$2"; PASSES="${3:-100}"

[ -f "$JAR" ] || { echo "Freerouting jar not found at $JAR" >&2; exit 1; }
actual="$(shasum -a 256 "$JAR" | cut -d' ' -f1)"
[ "$actual" = "$EXPECTED_SHA256" ] || { echo "jar checksum mismatch: $actual" >&2; exit 1; }

# Self-test: the sandbox must block both name resolution and direct connections.
if sandbox-exec -f "$PROFILE" curl -s -m 5 -o /dev/null https://api.github.com 2>/dev/null; then
  echo "sandbox does NOT block network (api.github.com reachable) - refusing to run" >&2; exit 1
fi
if sandbox-exec -f "$PROFILE" curl -s -m 5 -o /dev/null https://1.1.1.1 2>/dev/null; then
  echo "sandbox does NOT block network (1.1.1.1 reachable) - refusing to run" >&2; exit 1
fi
echo "sandbox check ok: no network inside the sandbox"

# Keep Freerouting's settings and log inside the project (hardware/tools is git-ignored), with
# analytics and telemetry off from the first start.
DATA="$HERE/../tools/freerouting/userdata"
mkdir -p "$DATA"
if [ ! -f "$DATA/freerouting.json" ]; then
  cat > "$DATA/freerouting.json" <<'JSON'
{
  "profile": {"id": "PROFILE_ID", "email": "", "allow_telemetry": false, "allow_contact": false},
  "usage_and_diagnostic_data": {"disable_analytics": true},
  "gui": {"enabled": false},
  "api_server": {"enabled": false},
  "mcp_server": {"enabled": false}
}
JSON
  # Freerouting needs a profile id (a random UUID, only stored locally).
  sed -i '' "s/PROFILE_ID/$(uuidgen | tr 'A-Z' 'a-z')/" "$DATA/freerouting.json"
fi
# Freerouting rewrites its settings file; force analytics and telemetry off on every run.
python3 - "$DATA/freerouting.json" <<'PY'
import json, sys
p = sys.argv[1]
d = json.load(open(p))
d.setdefault("profile", {}).update({"allow_telemetry": False, "allow_contact": False})
d.setdefault("usage_and_diagnostic_data", {})["disable_analytics"] = True
for k in ("gui", "api_server", "mcp_server"):
    d.setdefault(k, {})["enabled"] = False
json.dump(d, open(p, "w"), indent=2)
PY
export FREEROUTING__USER_DATA_PATH="$DATA"
export FREEROUTING__LOGGING__FILE__LOCATION="$DATA/freerouting.log"

exec sandbox-exec -f "$PROFILE" java -Djava.awt.headless=true -jar "$JAR" \
  --gui.enabled=false \
  --usage_and_diagnostic_data.disable_analytics=true \
  --profile.allow_telemetry=false \
  --api_server.enabled=false \
  --mcp_server.enabled=false \
  --router.autorouter.max_passes="$PASSES" \
  --router.autorouter.priority_net_classes=Analog \
  --router.job_timeout="${FR_TIMEOUT:-00:08:00}" \
  -de "$IN" -do "$OUT"
