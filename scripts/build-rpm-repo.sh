#!/bin/sh
# Builds a signed dnf repository under REPO/rpm from a directory of RPMs.
#
#   scripts/build-rpm-repo.sh REPO RPM_DIR
#
# REPO is the GitHub Pages checkout (the apt repo's root). Every RPM under RPM_DIR (searched
# recursively, as rpmbuild lays them out) except source and debug RPMs goes to REPO/rpm/<arch>/ (noarch ones to every architecture present), the packages are
# signed, createrepo_c writes the metadata and repomd.xml is signed (repo_gpgcheck). Existing
# packages stay, so older versions remain installable.
#
# GPG_PRIVATE_KEY (ASCII-armored secret key) signs; GPG_PASSPHRASE unlocks it if it has one.
# Without a key the repository is unsigned and its ttime.repo says gpgcheck=0.
# BASE_URL is where REPO is served (default: the project's GitHub Pages site).
# Needs createrepo_c, rpm (rpmsign) and gnupg.
set -eu
REPO=${1:?usage: build-rpm-repo.sh REPO RPM_DIR}
IN=${2:?usage: build-rpm-repo.sh REPO RPM_DIR}
BASE_URL=${BASE_URL:-https://ttime-ime.github.io/ttime}
OUT="$REPO/rpm"
mkdir -p "$OUT"

LIST=$(mktemp)
find "$IN" -name '*.rpm' ! -name '*.src.rpm' ! -name '*-debuginfo-*' ! -name '*-debugsource-*' | sort >"$LIST"

archs=""
while read -r f; do
  a=$(rpm -qp --qf '%{ARCH}' "$f" 2>/dev/null)
  [ "$a" = noarch ] && continue
  case " $archs " in *" $a "*) ;; *) archs="$archs $a" ;; esac
done <"$LIST"
[ -n "$archs" ] || { echo "build-rpm-repo.sh: no architecture RPMs in $IN" >&2; exit 1; }
# Architectures already in the repository keep getting the noarch packages too.
for d in "$OUT"/*/; do
  [ -d "$d/repodata" ] || continue
  a=$(basename "$d")
  case " $archs " in *" $a "*) ;; *) archs="$archs $a" ;; esac
done

NEW=""
while read -r f; do
  a=$(rpm -qp --qf '%{ARCH}' "$f")
  targets=$a
  [ "$a" = noarch ] && targets=$archs
  for t in $targets; do
    mkdir -p "$OUT/$t"
    cp -f "$f" "$OUT/$t/$(basename "$f")"
    NEW="$NEW $OUT/$t/$(basename "$f")"
  done
done <"$LIST"
rm -f "$LIST"

SIGNED=0
if [ -n "${GPG_PRIVATE_KEY:-}" ]; then
  SIGNED=1
  GNUPGHOME=$(mktemp -d)
  export GNUPGHOME
  chmod 700 "$GNUPGHOME"
  printf '%s\n' "$GPG_PRIVATE_KEY" | gpg --batch --import
  KEY_ID=$(gpg --batch --list-secret-keys --with-colons | awk -F: '/^sec:/ {print $5; exit}')
  [ -n "$KEY_ID" ] || { echo "GPG_PRIVATE_KEY imported but no secret key id found" >&2; exit 1; }
  # The passphrase goes in a file only this user can read, for the length of the run.
  PASSFILE="$GNUPGHOME/passphrase"
  ( umask 077; printf '%s' "${GPG_PASSPHRASE:-}" >"$PASSFILE" )
  gpg_sign() {
    gpg --batch --yes --pinentry-mode loopback --passphrase-file "$PASSFILE" --default-key "$KEY_ID" "$@"
  }
  # rpmsign runs gpg itself (its command line differs between rpm versions), so the passphrase
  # and batch mode go in this run's private gpg.conf instead of on that command line.
  printf 'batch\npinentry-mode loopback\npassphrase-file %s\n' "$PASSFILE" >"$GNUPGHOME/gpg.conf"
  for f in $NEW; do
    rpmsign --define "_gpg_name $KEY_ID" --addsign "$f" >/dev/null
  done
fi

for d in "$OUT"/*/; do
  [ -d "$d" ] || continue
  if [ -d "$d/repodata" ]; then createrepo_c --quiet --update "$d"; else createrepo_c --quiet "$d"; fi
  if [ "$SIGNED" = 1 ]; then
    rm -f "$d/repodata/repomd.xml.asc"
    gpg_sign --armor --detach-sign -o "$d/repodata/repomd.xml.asc" "$d/repodata/repomd.xml"
  fi
done

if [ "$SIGNED" = 1 ]; then
  gpg --batch --armor --export "$KEY_ID" >"$REPO/gpg.key"
  CHECK=1
  echo "signed the dnf repository with key $KEY_ID"
else
  CHECK=0
  echo "warning: GPG_PRIVATE_KEY unset; the dnf repository is unsigned" >&2
fi
cat >"$OUT/ttime.repo" <<REPOFILE
[ttime]
name=T-Time
baseurl=$BASE_URL/rpm/\$basearch
enabled=1
gpgcheck=$CHECK
repo_gpgcheck=$CHECK
gpgkey=$BASE_URL/gpg.key
REPOFILE
[ "$SIGNED" = 1 ] && rm -rf "$GNUPGHOME"
exit 0
