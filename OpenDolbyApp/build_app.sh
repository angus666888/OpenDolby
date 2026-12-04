#!/bin/zsh
set -e
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
APP_DIR="$SCRIPT_DIR/OpenDolby.app"
mkdir -p "$APP_DIR/Contents/MacOS" "$APP_DIR/Contents/Resources"
cp -f "$SCRIPT_DIR/AppIcon.icns" "$APP_DIR/Contents/Resources/AppIcon.icns"
cat > "$APP_DIR/Contents/Info.plist" << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIconFile</key>
    <string>AppIcon</string>
    <key>CFBundleExecutable</key>
    <string>OpenDolby</string>
    <key>CFBundleIdentifier</key>
    <string>angus.ai.OpenDolbyApp</string>
    <key>CFBundleName</key>
    <string>OpenDolby</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>1.0</string>
    <key>LSMinimumSystemVersion</key>
    <string>14.0</string>
</dict>
</plist>
PLIST
swiftc -O -parse-as-library \
  -framework SwiftUI -framework AppKit -framework IOKit \
  "$SCRIPT_DIR/OpenDolbyClient.swift" "$SCRIPT_DIR/OpenDolbyApp.swift" \
  -o "$APP_DIR/Contents/MacOS/OpenDolby"
echo "Built: $APP_DIR"
