#!/bin/sh
# Put kat.yaml and vis.yaml in the ESPHome Device Builder in Home Assistant as
# voerautomaat-kat.yaml and voerautomaat-vis.yaml. They hold everything that differs per feeder and
# take the shared part from GitHub (main), so the Device Builder and the ESPHome Update Manager build
# straight from the repository (PLAN.md §3.6). Run it when a device setting changes here; a change of
# the shared part or the component is just a push to main. This overwrites the Device Builder copies:
# copy settings changed there back to this repository first.
#
# Secrets are NOT copied: the Device Builder has its own secrets.yaml (shared with other devices)
# that holds the voerautomaat_* and wifi_* keys.
#
# Usage: ./deploy-device-builder.sh [ssh-host]   (default: tom-haos1)
set -eu
host="${1:-tom-haos1}"
dest=/mnt/data/supervisor/homeassistant/esphome
cd "$(dirname "$0")"

tar -cf - \
  -s '|^kat.yaml$|voerautomaat-kat.yaml|' \
  -s '|^vis.yaml$|voerautomaat-vis.yaml|' \
  kat.yaml vis.yaml \
  | ssh "$host" "cd $dest && tar -xf - && ls -l voerautomaat-*.yaml"
