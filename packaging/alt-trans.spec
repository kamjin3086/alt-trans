Name:           alt-trans
Version:        0.2.5
Release:        1%{?dist}
Summary:        Lightweight Wayland screen translation assistant
License:        MIT AND Apache-2.0 AND BSD-3-Clause
Source0:        %{name}-%{version}.tar.gz
Source1:        ctranslate2-4.8.1.tar.gz
Provides:       bundled(ctranslate2) = 4.8.1
Provides:       bundled(cpu_features)
Provides:       bundled(spdlog)
Provides:       bundled(ruy)
Provides:       bundled(cpuinfo)

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  pkgconfig(tesseract)
BuildRequires:  pkgconfig(lept)
BuildRequires:  pkgconfig(sentencepiece)
Requires:       libsecret
Requires:       qt6-qtwayland
Requires:       qt6-qtdeclarative
Requires:       tesseract-langpack-eng
Requires:       tesseract-langpack-chi_sim

%description
Global shortcut driven screen selection assistant for translation, OCR,
clipboard translation, and screenshots.

%prep
%autosetup -a 1

%build
%cmake -DCMAKE_BUILD_TYPE=Release -DALTRANS_CT2_SOURCE_DIR="$PWD/ctranslate2-4.8.1"
%cmake_build

%install
%cmake_install

%check
%ctest

%files
%license LICENSE
%license %{_datadir}/licenses/alt-trans/*-LICENSE
%doc README.md README.en.md ARCHITECTURE.md docs
%{_bindir}/alt-trans
%{_libexecdir}/alt-trans
%{_datadir}/applications/io.github.alttrans.desktop
%{_datadir}/metainfo/io.github.alttrans.metainfo.xml
%{_datadir}/icons/hicolor/scalable/apps/io.github.alttrans.svg
%{_datadir}/alt-trans

%changelog
* Fri Dec 04 2026 Alt-Trans contributors - 0.2.5-1
- Ship the MSVC runtime inside the Windows package: without
  VCRUNTIME140.dll the app died before creating a window on a clean
  machine, and CI now fails when a runtime DLL is missing.
- Stop the window from being left in the top-left corner without a
  title bar after the overlay closes; the QML binding on
  Window::visibility died on the first fullscreen round trip, so the
  window state is driven in code and the saved geometry is restored
  (or the window is centred) on the way out.
- Minimise before capturing for both the menu and the hotkey, so the
  app no longer photographs itself over the text being translated, and
  stay minimised afterwards instead of popping back over the result.

* Fri Dec 04 2026 Alt-Trans contributors - 0.2.4-1
- Let the model idle release be configured: never release (new
  default), 5/15/30/60 idle minutes, or release after each job.
- Capture the screen the main window sits on by default; the
  pointer's screen and the primary one are fallbacks, and picking
  a fixed monitor is still available.

* Thu Dec 03 2026 Alt-Trans contributors - 0.2.3-1
- Add a menu bar with session commands, language and provider
  switching, a shortcut list and an about box, and restore the
  settings window position after the overlay closes.
- Default shortcuts are now Super+Shift+Q (capture) and
  Super+Shift+W (clipboard), which no other desktop binds.

* Thu Dec 03 2026 Alt-Trans contributors - 0.2.2-1
- Resume interrupted model downloads, report sizes and progress,
  and raise the transfer stall timeout with automatic retries.
- Add a main-window entry in the result panel and drag the settings window
  from its header.

* Sat Sep 12 2026 Alt-Trans contributors - 0.1.0-1
- Initial Fedora package.
