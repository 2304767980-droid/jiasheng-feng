#!/bin/bash
set -e

echo "=== Starting APK Build ==="

if [ -f "gradlew" ]; then
  echo "Found gradlew, running build..."
  chmod +x gradlew
  ./gradlew assembleDebug --stacktrace
else
  echo "Error: gradlew not found!"
  echo "Please upload your unzipped Android project files first."
  exit 1
fi

echo "=== Build Complete ==="
