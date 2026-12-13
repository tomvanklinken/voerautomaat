#!/bin/sh
# Copy the feeder firmware to the ESPHome Device Builder in Home Assistant, where the ESPHome
# Update Manager compiles it (PLAN.md §3.6). Secrets are NOT copied: the Device Builder has its own
# secrets.yaml (shared with other devices) that holds the voerautomaat_* keys.
#
# Usage: ./deploy-device-builder.sh [ssh-host]   (default: tom-haos1)
set -eu
host="${1:-tom-haos1}"
dest=/mnt/data/supervisor/homeassistant/esphome
cd "$(dirname "$0")"

# The Device Builder lists one YAML per device, named after the device. Only the vis for now: the
# kat is not built yet (add kat.yaml with -s '|^kat.yaml$|voerautomaat-kat.yaml|' when it is).
tar -cf - \
  --exclude '__pycache__' \
  -s '|^vis.yaml$|voerautomaat-vis.yaml|' \
  vis.yaml common/feeder.yaml common/ha_dial.yaml \
  components/feeder/__init__.py components/feeder/feeder.h components/feeder/feeder.cpp \
  components/feeder/feeder_core.h components/feeder/feeder_core.cpp \
  | ssh "$host" "cd $dest && tar -xf - && ls -l voerautomaat-*.yaml common components/feeder"
