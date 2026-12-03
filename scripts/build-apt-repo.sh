#!/bin/sh
# Builds a Debian-style apt repository tree for suite "unstable".
#
# Usage:
#   scripts/build-apt-repo.sh <repo-root> <deb-dir>
#
# Copies *.deb from <deb-dir> into <repo-root>/pool/main/, keeps any debs
# already in the pool (so older versions remain installable), then writes
# dists/unstable/main/binary-{amd64,arm64}/Packages* and dists/unstable/Release.
#
# If GPG_PRIVATE_KEY is set (ASCII-armored secret key), also writes InRelease,
# Release.gpg, and gpg.key at the repo root. GPG_PASSPHRASE unlocks the key when
# it has a passphrase. Otherwise the repo is unsigned
# (fine for local smoke tests; apt needs [trusted=yes] for that).
set -eu

if [ "$#" -ne 2 ]; then
  echo "usage: $0 <repo-root> <deb-dir>" >&2
  exit 1
fi

mkdir -p "$1"
REPO=$(cd "$1" && pwd)
DEBDIR=$(cd "$2" && pwd)

mkdir -p "$REPO/pool/main"
# Bring in new packages; do not delete older ones already in the pool.
for deb in "$DEBDIR"/*.deb; do
  [ -f "$deb" ] || continue
  base=$(basename "$deb")
  cp -f "$deb" "$REPO/pool/main/$base"
done

if ! ls "$REPO/pool/main"/*.deb >/dev/null 2>&1; then
  echo "no .deb files in $REPO/pool/main" >&2
  exit 1
fi

# Emit one Packages stanza for a .deb (Filename relative to repo root).
emit_packages_stanza() {
  _deb_path=$1
  _rel=$2
  _size=$(wc -c <"$_deb_path" | tr -d ' ')
  _sha=$(sha256sum "$_deb_path" | awk '{print $1}')
  _md5=$(md5sum "$_deb_path" | awk '{print $1}')
  _ctrl=$(mktemp)
  if command -v dpkg-deb >/dev/null 2>&1; then
    dpkg-deb -f "$_deb_path" >"$_ctrl"
  else
    # Portable: control.tar.gz inside the .deb (ar archive).
    _inner=$(mktemp -d)
    (cd "$_inner" && ar x "$_deb_path" control.tar.gz control.tar.xz control.tar.zst 2>/dev/null || true)
    if [ -f "$_inner/control.tar.gz" ]; then
      tar -xzOf "$_inner/control.tar.gz" ./control >"$_ctrl"
    elif [ -f "$_inner/control.tar.xz" ]; then
      tar -xJOf "$_inner/control.tar.xz" ./control >"$_ctrl"
    else
      echo "cannot read control from $_deb_path" >&2
      rm -rf "$_inner" "$_ctrl"
      return 1
    fi
    rm -rf "$_inner"
  fi
  # Drop fields apt will recompute; keep the rest of the control file.
  awk '
    /^$/ { exit }
    /^(Filename|Size|MD5sum|SHA1|SHA256|SHA512):/ { next }
    { print }
  ' "$_ctrl"
  echo "Filename: $_rel"
  echo "Size: $_size"
  echo "MD5sum: $_md5"
  echo "SHA256: $_sha"
  echo
  rm -f "$_ctrl"
}

scan_arch() {
  _arch=$1
  _pkgfile=$2
  : >"$_pkgfile"
  for _deb in "$REPO/pool/main"/*.deb; do
    [ -f "$_deb" ] || continue
    case $(basename "$_deb") in
      *_"${_arch}".deb | *_all.deb) ;;
      *) continue ;;
    esac
    _rel="pool/main/$(basename "$_deb")"
    emit_packages_stanza "$_deb" "$_rel" >>"$_pkgfile"
  done
}

if command -v dpkg-scanpackages >/dev/null 2>&1; then
  for arch in amd64 arm64; do
    out="$REPO/dists/unstable/main/binary-$arch"
    mkdir -p "$out"
    (
      cd "$REPO"
      dpkg-scanpackages --multiversion --arch "$arch" pool/main /dev/null
    ) >"$out/Packages"
    gzip -9 -n -c "$out/Packages" >"$out/Packages.gz"
  done
else
  echo "dpkg-scanpackages not found; using portable control extract" >&2
  for arch in amd64 arm64; do
    out="$REPO/dists/unstable/main/binary-$arch"
    mkdir -p "$out"
    scan_arch "$arch" "$out/Packages"
    gzip -9 -n -c "$out/Packages" >"$out/Packages.gz"
  done
fi

# Release for the suite (paths relative to dists/unstable/).
SUITE="$REPO/dists/unstable"
{
  echo "Origin: T-Time"
  echo "Label: T-Time"
  echo "Suite: unstable"
  echo "Codename: unstable"
  echo "Architectures: amd64 arm64"
  echo "Components: main"
  echo "Description: T-Time IBus packages (unstable / pre-release stream)"
  echo "Date: $(date -Ru)"
  echo "Acquire-By-Hash: no"
  echo "SHA256:"
  (
    cd "$SUITE"
    find main -type f \( -name Packages -o -name 'Packages.gz' \) | sort | while read -r f; do
      size=$(wc -c <"$f" | tr -d ' ')
      hash=$(sha256sum "$f" | awk '{print $1}')
      printf " %s %8s %s\n" "$hash" "$size" "$f"
    done
  )
} >"$SUITE/Release"

rm -f "$SUITE/InRelease" "$SUITE/Release.gpg" "$REPO/gpg.key"

if [ -n "${GPG_PRIVATE_KEY:-}" ]; then
  GNUPGHOME=$(mktemp -d)
  export GNUPGHOME
  chmod 700 "$GNUPGHOME"
  printf '%s\n' "$GPG_PRIVATE_KEY" | gpg --batch --import
  KEY_ID=$(gpg --batch --list-secret-keys --with-colons | awk -F: '/^sec:/ {print $5; exit}')
  if [ -z "$KEY_ID" ]; then
    echo "GPG_PRIVATE_KEY imported but no secret key id found" >&2
    exit 1
  fi
  # The passphrase goes in on stdin (printf is a shell builtin, so it never shows
  # up in a process list); an empty one suits a key without a passphrase.
  sign() {
    printf '%s' "${GPG_PASSPHRASE:-}" | gpg --batch --yes --pinentry-mode loopback \
      --passphrase-fd 0 --default-key "$KEY_ID" "$@" "$SUITE/Release" || {
      echo "signing failed: if the key has a passphrase, set GPG_PASSPHRASE (secret APT_GPG_PASSPHRASE)" >&2
      exit 1
    }
  }
  sign --armor --detach-sign -o "$SUITE/Release.gpg"
  sign --clearsign -o "$SUITE/InRelease"
  gpg --batch --armor --export "$KEY_ID" >"$REPO/gpg.key"
  rm -rf "$GNUPGHOME"
  echo "signed suite unstable with key $KEY_ID"
else
  echo "warning: GPG_PRIVATE_KEY unset; apt repo is unsigned" >&2
fi

# Landing page for humans (GitHub Pages root).
cat >"$REPO/index.html" <<'EOF'
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <title>T-Time package repositories</title>
  <style>
    body { font-family: system-ui, sans-serif; max-width: 42rem; margin: 2rem auto; padding: 0 1rem; line-height: 1.45; }
    code, pre { background: #f4f4f4; border-radius: 4px; }
    pre { padding: 0.75rem 1rem; overflow-x: auto; }
    code { padding: 0.1rem 0.35rem; }
  </style>
</head>
<body>
  <h1>T-Time package repositories</h1>
  <p>Suite <strong>unstable</strong> — <code>ibus-ttime</code> (IBus) and
  <code>fcitx5-ttime</code> (Fcitx5) packages for amd64 and arm64 from GitHub
  releases; install the one that matches your session. Not Debian official.
  The Sanskrit word list (<code>ttime-data-sanskrit</code>) is CC BY-NC-SA 3.0
  (non-commercial).</p>
  <h2>Install</h2>
  <pre>curl -fsSL https://ttime-ime.github.io/ttime/gpg.key \
  | sudo gpg --dearmor -o /usr/share/keyrings/ttime-archive-keyring.gpg

echo 'deb [signed-by=/usr/share/keyrings/ttime-archive-keyring.gpg] https://ttime-ime.github.io/ttime unstable main' \
  | sudo tee /etc/apt/sources.list.d/ttime.list

sudo apt update
sudo apt install ibus-ttime
# or: sudo apt install fcitx5-ttime
</pre>
  <p><code>apt</code> fetches the other T-Time packages these need, the artwork and the
  Sanskrit word list included. If <code>gpg.key</code> is missing, the repo was
  published unsigned; do not use it.</p>
  <h2>Fedora (dnf)</h2>
  <p>The <code>fcitx5-ttime</code> and <code>ibus-ttime</code> RPMs (x86_64 and aarch64), signed
  with the same key. They conflict, as the Debian packages do; the Sanskrit word list is the separate
  <code>-data-sanskrit</code> package.</p>
  <pre>sudo curl -fsSL -o /etc/yum.repos.d/ttime.repo https://ttime-ime.github.io/ttime/rpm/ttime.repo
sudo dnf install ibus-ttime
# or: sudo dnf install fcitx5-ttime</pre>
  <h2>Arch (pacman)</h2>
  <p>x86_64 only. Trust the key once, then add the repository:</p>
  <pre>curl -fsSLO https://ttime-ime.github.io/ttime/gpg.key
sudo pacman-key --add gpg.key
sudo pacman-key --lsign-key "$(gpg --show-keys --with-colons gpg.key | awk -F: '/^fpr/ {print $10; exit}')"

# append to /etc/pacman.conf:
[ttime]
SigLevel = Required
Server = https://ttime-ime.github.io/ttime/arch/$arch

sudo pacman -Sy ibus-ttime
# or: sudo pacman -Sy fcitx5-ttime</pre>
  <p><a href="https://github.com/ttime-ime/ttime">Source</a> ·
  <a href="https://github.com/ttime-ime/ttime/blob/main/packaging/README.md">Packaging notes</a></p>
</body>
</html>
EOF

echo "apt repo ready under $REPO (suite unstable)"
