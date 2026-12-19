#!/bin/bash
# Xcode automatic signing using a team App Store Connect API key.
set -euo pipefail
: "${APPLE_TEAM_ID:?}" "${ASC_KEY_ID:?}" "${ASC_ISSUER_ID:?}" "${ASC_KEY_P8:?}"
umask 077
work=$(mktemp -d)
trap 'rm -f "$work/AuthKey.p8"' EXIT
printf '%s\n' "$ASC_KEY_P8" > "$work/AuthKey.p8"
unset ASC_KEY_P8
auth=(-allowProvisioningUpdates -authenticationKeyPath "$work/AuthKey.p8"
      -authenticationKeyID "$ASC_KEY_ID" -authenticationKeyIssuerID "$ASC_ISSUER_ID")
xcodebuild -quiet -project RiskConsole.xcodeproj -scheme RiskConsole -configuration Release \
  -destination 'generic/platform=iOS' -archivePath "$work/RiskConsole.xcarchive" \
  DEVELOPMENT_TEAM="$APPLE_TEAM_ID" "${auth[@]}" archive
plutil -create xml1 "$work/upload.plist"
plutil -insert method -string app-store-connect "$work/upload.plist"
plutil -insert destination -string upload "$work/upload.plist"
plutil -insert teamID -string "$APPLE_TEAM_ID" "$work/upload.plist"
plutil -insert signingStyle -string automatic "$work/upload.plist"
plutil -insert manageAppVersionAndBuildNumber -bool YES "$work/upload.plist"
xcodebuild -exportArchive -archivePath "$work/RiskConsole.xcarchive" \
  -exportOptionsPlist "$work/upload.plist" -exportPath "$work/export" "${auth[@]}"
