#!/bin/sh
set -e
cd "$(dirname "$0")/.."
swift build -c release
app="Portfolio.app"
rm -rf "$app"
mkdir -p "$app/Contents/MacOS"
cp .build/release/PortfolioApp "$app/Contents/MacOS/Portfolio"
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key><string>Portfolio</string>
    <key>CFBundleDisplayName</key><string>Portfolio</string>
    <key>CFBundleIdentifier</key><string>local.portfolio.app</string>
    <key>CFBundleExecutable</key><string>Portfolio</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>0.1</string>
    <key>CFBundleVersion</key><string>1</string>
    <key>LSMinimumSystemVersion</key><string>14.0</string>
    <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST
echo "Built $app"
