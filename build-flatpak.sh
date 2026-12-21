#!/bin/bash
set -euo pipefail

REPO_DIR="$PWD/build/flatpak-repo"

if [ ! -d "$REPO_DIR" ]; then
	mkdir "$REPO_DIR"
fi

#flatpak install flathub org.kde.Sdk/x86_64/5.15-25.08 org.kde.Platform/x86_64/5.15-25.08 org.freedesktop.Sdk.Extension.llvm20/x86_64/25.08 org.freedesktop.Sdk.Extension.rust-stable/x86_64/25.08

# Don't leave a previous bundle behind if the build fails.
rm -f build/com.github.kwijybo.stretchlimo.flatpak

flatpak-builder --repo="$REPO_DIR" build/flatpak com.github.kwijybo.stretchlimo.json --force-clean --require-changes --disable-tests --disable-updates
flatpak build-bundle "$REPO_DIR" build/com.github.kwijybo.stretchlimo.flatpak com.github.kwijybo.stretchlimo

