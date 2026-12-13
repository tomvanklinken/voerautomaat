#!/bin/sh
# Put the two device files of device-builder/ in the ESPHome Device Builder in Home Assistant. They
# point to firmware/kat.yaml and firmware/vis.yaml on GitHub (main), so the Device Builder and the
# ESPHome Update Manager build straight from the repository (PLAN.md §3.6). Only needed once, or
# when a device file changes; a release itself is a push to main.
#
# Secrets are NOT copied: the Device Builder has its own secrets.yaml (shared with other devices)
# that holds the voerautomaat_* and wifi_* keys.
#
# Usage: ./deploy-device-builder.sh [ssh-host]   (default: tom-haos1)
set -eu
host="${1:-tom-haos1}"
dest=/mnt/data/supervisor/homeassistant/esphome
cd "$(dirname "$0")/device-builder"

tar -cf - voerautomaat-kat.yaml voerautomaat-vis.yaml \
  | ssh "$host" "cd $dest && tar -xf - && ls -l voerautomaat-*.yaml"
