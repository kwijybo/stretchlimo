#!/bin/bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$REPO_ROOT"

APP_ID="com.github.kwijybo.stretchlimo"
MANIFEST="$REPO_ROOT/$APP_ID.json"
REPO_DIR="$REPO_ROOT/build/flatpak-repo"
BUNDLE="$REPO_ROOT/build/$APP_ID.flatpak"
ARCH="$(uname -m)"

if [ ! -d "$REPO_DIR" ]; then
	mkdir -p "$REPO_DIR"
fi

#flatpak install flathub org.kde.Sdk/x86_64/5.15-25.08 org.kde.Platform/x86_64/5.15-25.08 org.freedesktop.Sdk.Extension.llvm20/x86_64/25.08 org.freedesktop.Sdk.Extension.rust-stable/x86_64/25.08

# Don't leave a previous bundle behind if the build fails.
rm -f "$BUNDLE"

can_use_flatpak_builder() {
	command -v flatpak-builder >/dev/null 2>&1 || return 1
	command -v bwrap >/dev/null 2>&1 || return 1
	bwrap --ro-bind / / true >/dev/null 2>&1
}

build_with_chroot_sdk() {
	local sdk_root="${FLATPAK_SDK_ROOT:-/tmp/sdkroot}"
	local chroot_repo="/run/build/limo"
	local install_manifest="$sdk_root/tmp/limo-install-root"
	local app_dir="$REPO_ROOT/build/flatpak-fallback"

	if [ ! -x "$sdk_root/usr/bin/cmake" ] || [ ! -x "$sdk_root/usr/bin/ninja" ] ||
		[ ! -d "$sdk_root/run/build/limo/build" ] || [ ! -d "$sdk_root/app/lib" ]; then
		echo "Error: flatpak-builder cannot run here and the SDK chroot fallback is unavailable." >&2
		echo "Set FLATPAK_SDK_ROOT to an extracted org.kde.Sdk chroot, or run on a host with working bwrap/user namespaces." >&2
		exit 1
	fi

	echo "flatpak-builder sandbox is unavailable; using the extracted SDK chroot fallback." >&2
	if ! command -v rsync >/dev/null 2>&1; then
		echo "Error: rsync is required for the SDK chroot fallback." >&2
		exit 1
	fi

	rsync -a --delete \
		--exclude='build' \
		--exclude='build-native' \
		--exclude='unrar' \
		--exclude='build-flatpak.sh' \
		--exclude='.git' \
		--exclude='.flatpak-builder' \
		--exclude='.opencode' \
		"$REPO_ROOT/" "$sdk_root$chroot_repo/"

	chroot "$sdk_root" /usr/bin/env -i \
		HOME=/root \
		PATH=/usr/local/bin:/usr/lib/sdk/rust-stable/bin:/usr/lib/sdk/llvm20/bin:/usr/bin:/bin:/usr/sbin:/sbin \
		LD_LIBRARY_PATH=/usr/lib/sdk/llvm20/lib:/usr/lib/sdk/rust-stable/lib \
		/bin/bash -c "cd $chroot_repo/build && cmake -S $chroot_repo -B $chroot_repo/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DIS_FLATPAK=ON -DBUILD_TESTING=OFF && cmake --build $chroot_repo/build --target limo --parallel && rm -rf /tmp/limo-install-root && DESTDIR=/tmp/limo-install-root cmake --install $chroot_repo/build"

	rm -rf "$app_dir"
	mkdir -p "$app_dir/files"
	cp -a "$install_manifest/app/." "$app_dir/files/"
	mkdir -p "$app_dir/files/lib"
	if ! compgen -G "$sdk_root/app/lib/libloot.so*" >/dev/null; then
		echo "Error: libloot was not found in '$sdk_root/app/lib'." >&2
		exit 1
	fi
	cp -a "$sdk_root/app/lib"/libloot.so* "$app_dir/files/lib/"
	rm -rf "$install_manifest"

	if ! command -v python3 >/dev/null 2>&1; then
		echo "Error: python3 is required for the SDK chroot fallback." >&2
		exit 1
	fi
	mapfile -t FINISH_ARGS < <(python3 - "$MANIFEST" "$app_dir/metadata" "$ARCH" <<'PY'
import json
import sys

manifest_path, output_path, arch = sys.argv[1], sys.argv[2], sys.argv[3]
with open(manifest_path, encoding="utf-8") as manifest_file:
    manifest = json.load(manifest_file)

runtime_version = manifest["runtime-version"]
metadata = [
    "[Application]",
    f"name={manifest['app-id']}",
    f"runtime={manifest['runtime']}/{arch}/{runtime_version}",
    f"sdk={manifest['sdk']}/{arch}/{runtime_version}",
    f"command={manifest['command']}",
    "",
]
with open(output_path, "w", encoding="utf-8") as metadata_file:
    metadata_file.write("\n".join(metadata))

for argument in manifest.get("finish-args", []):
    print(argument)
PY
	)
	flatpak build-finish "${FINISH_ARGS[@]}" "$app_dir"

	rm -rf "$REPO_DIR"
	mkdir -p "$REPO_DIR"
	flatpak build-export --disable-sandbox --arch="$ARCH" "$REPO_DIR" "$app_dir" master
	flatpak build-bundle "$REPO_DIR" "$BUNDLE" "$APP_ID" master
	rm -rf "$app_dir"
}

if can_use_flatpak_builder; then
	flatpak-builder --repo="$REPO_DIR" build/flatpak "$MANIFEST" --force-clean --require-changes --disable-tests --disable-updates
	flatpak build-bundle "$REPO_DIR" "$BUNDLE" "$APP_ID"
else
	build_with_chroot_sdk
fi
