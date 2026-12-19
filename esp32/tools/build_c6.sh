#!/bin/sh
# The ESP32-C6's firmware, ESP-Hosted's own with WiFi and Bluetooth, the version this firmware's side is: for a board whose C6
# came with one too old for MagicBand+ (the log says so). -> build-c6/c6.bin; then tools/flash.sh --c6, and `c6 update` in the log.
set -e
cd "$(dirname "$0")/.."
[ -d managed_components/espressif__esp_hosted ] || { echo "first tools/build.sh: it fetches ESP-Hosted" >&2; exit 1; }
B=build-c6; mkdir -p $B
rm -rf $B/src; cp -R managed_components/espressif__esp_hosted/examples/ota/coprocessor_ota/cp $B/src
VERSION=$(sed -nE 's/.*esp_hosted: *"([0-9.]+)".*/\1/p' main/idf_component.yml)
sed -i '' "s/version: '\*'/version: '$VERSION'/" $B/src/main/idf_component.yml
# (Bluetooth is off in it, twice: those lines out, as the first of several is the one that counts)
sed -i '' '/^CONFIG_BT_ENABLED=n/d' $B/src/sdkconfig.defaults $B/src/sdkconfig.defaults.esp32c6
rm -rf $B/build
cat >> $B/src/sdkconfig.defaults <<'EOF'
CONFIG_ESP_HOSTED_CP_FEAT_BT=y
CONFIG_ESP_HOSTED_CP_BT_ENABLED=y
CONFIG_ESP_HOSTED_CP_FEAT_BT_HCI_VHCI=y
CONFIG_BT_ENABLED=y
CONFIG_BT_CONTROLLER_ONLY=y
EOF
container run --rm --memory 4g --cpus 4 -v "$PWD/$B:/c6" -w /c6/src espressif/idf:v6.1 \
    sh -c "idf.py -B /c6/build -D IDF_TARGET=esp32c6 build && cp /c6/build/eh_*.bin /c6/c6.bin 2>/dev/null || cp \$(ls /c6/build/*.bin | grep -v ota_data | head -1) /c6/c6.bin" > $B/build.log 2>&1 \
    || { grep -nE 'error|Error' $B/build.log | head -20; echo "the build failed: $B/build.log" >&2; exit 1; }
for k in BT_ENABLED BT_CONTROLLER_ONLY ESP_HOSTED_CP_FEAT_BT_HCI_VHCI ESP_HOSTED_CP_FEAT_WIFI; do
    grep -q "^CONFIG_$k=y" $B/src/sdkconfig || { echo "it was built without $k" >&2; rm -f $B/c6.bin; exit 1; }
done
grep -E 'bytes\. ' $B/build.log | sort -u; ls -l $B/c6.bin
