# DRAFT spec for the IBus frontend (COPR / local builds / release assets). NOT yet suitable for official Fedora:
# see packaging/fedora/README.md ("Blockers") for the list of what must change
# (bundled SQLite via the `rusqlite` "bundled" feature, vendored crates, the
# non-commercial Sanskrit word list).

# Pre-release tags: upstream "1.2.0-rc.3" becomes RPM "1.2.0~rc.3" (the "~" sorts
# BEFORE 1.2.0, just as "-rc" does upstream). packaging/fedora/make-srpm.sh passes
# upstream_version in with --define (read from Cargo.toml); the default below is
# a 0.0.0 placeholder (scripts/check-version.sh forbids a hand-written version).
%{!?upstream_version: %global upstream_version 0.0.0}
%global rpm_version %(echo '%{upstream_version}' | sed 's/-/~/')
# CMake wants plain digits (x.y.z); strip any "-rc.N" for it.
%global base_version %(echo '%{upstream_version}' | sed 's/-.*//')

Name:           ibus-ttime
Version:        %{rpm_version}
Release:        1%{?dist}
Summary:        Tibetan (EWTS) input method for IBus

# Same as fcitx5-ttime: see that spec for the breakdown.
License:        (MIT OR Apache-2.0) AND OFL-1.1 AND blessing AND CC-BY-4.0
URL:            https://github.com/ttime-ime/ttime
Source0:        %{url}/releases/download/v%{upstream_version}/ttime-%{upstream_version}.tar.gz
# Output of `cargo vendor --locked`, made by packaging/fedora/make-srpm.sh.
Source1:        ttime-%{upstream_version}-vendor.tar.gz

ExclusiveArch:  x86_64 aarch64

BuildRequires:  cargo-rpm-macros >= 24
BuildRequires:  rust
BuildRequires:  cargo
BuildRequires:  gcc
BuildRequires:  make
BuildRequires:  pkgconfig
BuildRequires:  desktop-file-utils
BuildRequires:  pkgconfig(ibus-1.0)
BuildRequires:  pkgconfig(gtk4)
BuildRequires:  pkgconfig(json-glib-1.0)
BuildRequires:  pkgconfig(libsoup-3.0)
BuildRequires:  pkgconfig(webkitgtk-6.0)
BuildRequires:  pkgconfig(x11)
BuildRequires:  pkgconfig(glib-2.0)

Requires:       ibus
# Both frontends install /usr/share/ttime; install one.
Conflicts:      fcitx5-ttime
# The Sanskrit list is CC BY-NC-SA 3.0, so it is a separate package, installed by
# default (Recommends) while the licences are cleared up. It is named for the
# frontend because the Fcitx5 spec builds its own copy; the two conflict.
Recommends: dnf installs Recommends by default). It is named for
# the frontend because the Fcitx5 spec builds its own copy; the two conflict.
Recommends:       ibus-ttime-data-sanskrit = %{version}-%{release}

# Bundled dependency declarations (Fedora requires these for vendored sources).
# Regenerate with: cargo tree -p ttime-ffi --prefix none -e normal --format '{p}'
Provides:       bundled(crate(ahash)) = 0.8.15
Provides:       bundled(crate(bitflags)) = 2.13.2
Provides:       bundled(crate(cfg-if)) = 1.0.5
Provides:       bundled(crate(fallible-iterator)) = 0.3.0
Provides:       bundled(crate(fallible-streaming-iterator)) = 0.1.9
Provides:       bundled(crate(hashbrown)) = 0.14.5
Provides:       bundled(crate(hashlink)) = 0.9.1
Provides:       bundled(crate(libsqlite3-sys)) = 0.30.1
Provides:       bundled(crate(once_cell)) = 1.21.4
Provides:       bundled(crate(rusqlite)) = 0.32.1
Provides:       bundled(crate(smallvec)) = 1.16.6
Provides:       bundled(crate(zerocopy)) = 0.8.66
Provides:       bundled(sqlite) = 3.46.0

%description
T-Time is a Tibetan input method that types Tibetan script from EWTS (Extended
Wylie Transliteration Scheme). This package is the IBus engine, with the Symbols
and Stacker palettes, the dictionary window and the Preferences program.
The Rust core is linked statically into the engine.

%package -n ibus-ttime-data-sanskrit
Summary:        Sanskrit (IAST) word list for T-Time suggestions (IBus)
BuildArch:      noarch
License:        CC-BY-NC-SA-3.0
Conflicts:      ttime-data-sanskrit

%description -n ibus-ttime-data-sanskrit
Word list (headwords and frequency counts, no definitions) used by T-Time for
Sanskrit transliteration suggestions. Derived from the Cologne Digital Sanskrit
Lexicon and the Digital Corpus of Sanskrit.

LICENSE NOTICE: licensed CC BY-NC-SA 3.0, which forbids commercial use. It is
separate from the MIT OR Apache-2.0 license of T-Time's code.

%prep
%autosetup -n ttime-%{upstream_version} -a1
%cargo_prep -v vendor

%build
# Build only the C-ABI crate and read the system libraries its static library needs.
%{__cargo} rustc %{__cargo_common_opts} --profile rpm -p ttime-ffi --crate-type staticlib --color never \
    -- --print=native-static-libs 2>&1 | tee cargo-ffi-build.log
NATIVE=$(sed -n 's/^note: native-static-libs: //p' cargo-ffi-build.log | tail -n 1)
test -n "$NATIVE"
FFI_LIB="$PWD/target/rpm/libttime_ffi.a"
test -f "$FFI_LIB"
# The upstream script compiles the engine and Preferences; it takes the Rust library
# from here instead of running cargo itself (offline build).
TTIME_FFI_LIB="$FFI_LIB" TTIME_NATIVE_LIBS="$NATIVE" \
    TTIME_CFLAGS="-g -fPIE -pie -Wl,--build-id=sha1" ./scripts/build-linux-ibus.sh

%install
# The upstream install script owns the file list.
DESTDIR=%{buildroot} PREFIX=%{_prefix} ./scripts/install-linux-prefix.sh
# Debian-specific docs installed by the script; Fedora uses %%license / %%doc.
rm -rf %{buildroot}%{_docdir}/ibus-ttime
test -x %{buildroot}%{_libexecdir}/ibus-engine-ttime
desktop-file-validate %{buildroot}%{_datadir}/applications/ttime-settings.desktop

%check
# ttime-ffi is left out: its cdylib link fails on x86_64 under the RPM linker flags (the
# FFI is exercised by CI's FFI smoke tests and by the engine itself linking the static library).
%cargo_test -- -p ttime-core

%files
%license LICENSE-MIT LICENSE-APACHE NOTICE
%license macos/Resources/OFL-NotoSerifTibetan.txt
%license macos/Resources/Fonts/OFL-Nunito.txt
%doc README.md CHANGELOG.md
%{_libexecdir}/ibus-engine-ttime
%{_libexecdir}/ttime-settings
%{_datadir}/ibus/component/ttime.xml
%{_datadir}/applications/ttime-settings.desktop
%dir %{_datadir}/ttime
%{_datadir}/ttime/*
%exclude %{_datadir}/ttime/iast-lexicon.tsv

%files -n ibus-ttime-data-sanskrit
%license data/sanskrit/README.md
%dir %{_datadir}/ttime
%{_datadir}/ttime/iast-lexicon.tsv

%changelog
* Wed Dec 02 2026 T-Time contributors <noreply@ttime-ime.github.io> - %{version}-1
- Initial DRAFT spec: IBus engine and Preferences
