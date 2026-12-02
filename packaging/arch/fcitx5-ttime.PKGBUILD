# Maintainer: T-Time contributors
# Build via scripts/package-linux-fcitx5-arch.sh (rewrites pkgver from Cargo.toml).
pkgname=fcitx5-ttime
pkgver=0.0.0
pkgrel=1
pkgdesc="Tibetan EWTS input method for Fcitx5 (T-Time; includes ttime-ui + Preferences)"
arch=('x86_64' 'aarch64')
url="https://github.com/ttime-ime/ttime"
# Code: MIT OR Apache-2.0. Bundled IAST lexicon: CC BY-NC-SA 3.0 (see data/sanskrit/).
license=('MIT' 'Apache-2.0' 'CC-BY-NC-SA-3.0')
depends=('fcitx5>=5.1.12' 'gtk4' 'json-glib' 'libsoup3' 'webkitgtk-6.0' 'libx11')
makedepends=('rust' 'cargo' 'cmake' 'pkgconf' 'fcitx5>=5.1.12' 'gtk4' 'json-glib' 'libsoup3' 'webkitgtk-6.0' 'libx11')
# Both this package and ibus-ttime install /usr/share/ttime — install one frontend.
conflicts=('ibus-ttime')
source=("$pkgname-$pkgver.tar.gz::https://github.com/ttime-ime/ttime/archive/refs/tags/v$pkgver.tar.gz")
sha256sums=('SKIP')
# makepkg's default LTO turns the bundled SQLite (built by the cc crate) into GCC LTO objects
# that a plain link of the Rust static library cannot resolve.
options=('!lto')
install=$pkgname.install

prepare() {
  if [ -d "$srcdir/ttime-$pkgver" ]; then
    :
  elif [ -d "$srcdir/ttime" ]; then
    mv "$srcdir/ttime" "$srcdir/ttime-$pkgver"
  else
    echo "unexpected source layout in $srcdir" >&2
    ls -la "$srcdir" >&2
    return 1
  fi
}

build() {
  cd "$srcdir/ttime-$pkgver"
  export CARGO_HOME="${srcdir}/.cargo"
  ./scripts/build-linux-fcitx5.sh
}

package() {
  cd "$srcdir/ttime-$pkgver"
  DESTDIR="$pkgdir" PREFIX=/usr ./scripts/install-linux-fcitx5-prefix.sh
  install -Dm644 LICENSE-MIT "$pkgdir/usr/share/licenses/$pkgname/LICENSE-MIT"
  install -Dm644 LICENSE-APACHE "$pkgdir/usr/share/licenses/$pkgname/LICENSE-APACHE"
  install -Dm644 data/sanskrit/README.md "$pkgdir/usr/share/licenses/$pkgname/README.sanskrit"
}
