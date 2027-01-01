# Source this file from the project root, from bash or zsh: . ./export.sh
export IDF_VERSION="${IDF_VERSION:-v6.1.1}"
# ESP32-S3
# export PORT="${PORT:-/dev/ttyACM0}"
# export DEVICE_ID="${DEVICE_ID:-beacon-hunt-85f194}"  # for espet and hunt-tui
export PORT="${PORT:-/dev/ttyUSB0}"
export DEVICE_ID="${DEVICE_ID:-beacon-hunt-d7fc40}"  # for espet and hunt-tui
. ./esp-pet-framework/export.sh
