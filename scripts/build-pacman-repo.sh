#!/bin/sh
# Builds a signed pacman repository under REPO/arch/<arch> from a directory of packages.
#
#   scripts/build-pacman-repo.sh REPO PKG_DIR
#
# REPO is the GitHub Pages checkout (the apt repo's root). Each *.pkg.tar.zst in PKG_DIR is
# copied to REPO/arch/<arch>/, signed (a detached .sig beside it), and repo-add writes the
# database ttime.db, which is signed too. Packages already there stay (the database keeps the
# newest of each). Symbolic links are replaced by copies, which GitHub Pages needs.
#
# GPG_PRIVATE_KEY (ASCII-armored secret key) signs; GPG_PASSPHRASE unlocks it if it has one.
# Without a key the repository is unsigned (use SigLevel = Optional TrustAll to try it).
# Needs repo-add (the pacman package) and gnupg.
set -eu
REPO=${1:?usage: build-pacman-repo.sh REPO PKG_DIR}
IN=${2:?usage: build-pacman-repo.sh REPO PKG_DIR}

SIGNED=0
if [ -n "${GPG_PRIVATE_KEY:-}" ]; then
  SIGNED=1
  GNUPGHOME=$(mktemp -d)
  export GNUPGHOME
  chmod 700 "$GNUPGHOME"
  printf '%s\n' "$GPG_PRIVATE_KEY" | gpg --batch --import
  KEY_ID=$(gpg --batch --list-secret-keys --with-colons | awk -F: '/^sec:/ {print $5; exit}')
  [ -n "$KEY_ID" ] || { echo "GPG_PRIVATE_KEY imported but no secret key id found" >&2; exit 1; }
  PASSFILE="$GNUPGHOME/passphrase"
  ( umask 077; printf '%s' "${GPG_PASSPHRASE:-}" >"$PASSFILE" )
  gpg_sign() {
    gpg --batch --yes --pinentry-mode loopback --passphrase-file "$PASSFILE" --default-key "$KEY_ID" "$@"
  }
fi

found=0
for f in "$IN"/*.pkg.tar.zst; do
  [ -f "$f" ] || continue
  found=1
  # The architecture is the last field of the file name: name-ver-rel-arch.pkg.tar.zst.
  base=$(basename "$f" .pkg.tar.zst)
  arch=${base##*-}
  dir="$REPO/arch/$arch"
  mkdir -p "$dir"
  cp -f "$f" "$dir/"
  if [ "$SIGNED" = 1 ]; then
    rm -f "$dir/$(basename "$f").sig"
    gpg_sign --detach-sign -o "$dir/$(basename "$f").sig" "$dir/$(basename "$f")"
  fi
done
[ "$found" = 1 ] || { echo "build-pacman-repo.sh: no packages in $IN" >&2; exit 1; }

for dir in "$REPO"/arch/*/; do
  [ -d "$dir" ] || continue
  (
    cd "$dir"
    # Not --sign: repo-add would call gpg through an agent, which cannot take the passphrase.
    rm -f ttime.db ttime.db.sig ttime.files ttime.files.sig
    repo-add ttime.db.tar.zst ./*.pkg.tar.zst >/dev/null
    # Pages serves copies, not links.
    cp -f --remove-destination ttime.db.tar.zst ttime.db 2>/dev/null || cp -f ttime.db.tar.zst ttime.db
    cp -f --remove-destination ttime.files.tar.zst ttime.files 2>/dev/null || cp -f ttime.files.tar.zst ttime.files
  )
  if [ "$SIGNED" = 1 ]; then
    for n in ttime.db ttime.files; do
      rm -f "$dir/$n.sig" "$dir/$n.tar.zst.sig"
      gpg_sign --detach-sign -o "$dir/$n.sig" "$dir/$n"
      cp -f "$dir/$n.sig" "$dir/$n.tar.zst.sig"
    done
  fi
done

if [ "$SIGNED" = 1 ]; then
  gpg --batch --armor --export "$KEY_ID" >"$REPO/gpg.key"
  echo "signed the pacman repository with key $KEY_ID"
  rm -rf "$GNUPGHOME"
else
  echo "warning: GPG_PRIVATE_KEY unset; the pacman repository is unsigned" >&2
fi
