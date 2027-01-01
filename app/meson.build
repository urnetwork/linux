# URnetwork Linux — TWO binaries since the daemon split (linux/MIGRATION.md):
#
#   urnetwork   the unprivileged GUI (gtkmm4 + libadwaita, urnet::DeviceRemote,
#               control client). Shipped as the user's AppImage, NEVER
#               installed by a package — /usr/bin/urnetwork is the daemon
#               package's launcher script (workstream B), so this target is
#               install:false and the AppImage build takes it from the build
#               dir.
#   urnetworkd  the root daemon (urnet::DeviceLocal + tun + IoLoop + control
#               socket + privileged GeoClue write). NO GUI dependency of any
#               kind — gio/glib, nlohmann_json, threads and the SDK only; the
#               daemon package must install without pulling GTK.
#
# This file is the single source of truth for the installed layout: workstream
# B packages `meson install --destdir` output verbatim, so every path below
# matches MIGRATION.md's table exactly.
# See README.md. SPDX-License-Identifier: MPL-2.0
project('urnetwork', 'cpp',
  version : '0.0.1',
  default_options : ['cpp_std=c++17', 'warning_level=2'])

# GUI toolkit deps are a FEATURE, not a hard requirement: the daemon must be
# buildable on an image that has no GTK4 at all. That is not hypothetical --
# Ubuntu 22.04 does not package libgtkmm-4.0, and 22.04 is exactly where the
# daemon wants to be built (measured: a 22.04 daemon references GLIBC_2.34, a
# 24.04 one GLIBC_2.38, and the .deb declares >= 2.35). With `gui` at its
# default 'auto' a GTK-less image quietly builds the daemon half only;
# -Dgui=enabled makes a missing toolkit a hard error for the AppImage build.
gtkmm   = dependency('gtkmm-4.0', required : get_option('gui'))     # GTK4 C++ bindings (GUI only)
adwaita = dependency('libadwaita-1', required : get_option('gui'))  # libadwaita (C API; GUI only)
# Secret Service backing for the GUI-owned RPC credentials (upstream's
# RpcSessionStore/SecretServiceRpcSessionStore). GUI-only, like gtkmm.
libsecret = dependency('libsecret-1', required : get_option('gui'))
# The in-app updater's HTTP client (src/UpdateChecker.cpp): the release list
# and the AppImage download, over GIO's TLS (glib-networking, which the
# AppImage already bundles with the GLib family). GUI-only, like gtkmm --
# the daemon never fetches anything. Ubuntu 24.04 ships it as
# libsoup-3.0-dev; the GNOME Flatpak runtime carries it.
libsoup = dependency('libsoup-3.0', required : get_option('gui'))
# The updater's signed SHA256SUMS check (src/UpdateSignature.hpp): ed25519
# through OpenSSL 3's EVP. GUI and tests only -- the daemon never verifies a
# download.
libcrypto = dependency('libcrypto', version : '>= 3.0', required : get_option('gui'))
build_gui = gtkmm.found() and adwaita.found()

gio     = dependency('gio-2.0')         # raw GDBus C API for the SNI tray (also brings glib/gobject)
# GDesktopAppInfo, behind the app list of Settings > App split rules and the
# launchers its rules make (src/AppLaunchers.cpp). GUI only, like gtkmm.
gio_unix = dependency('gio-unix-2.0', required : get_option('gui'))
json    = dependency('nlohmann_json')
threads = dependency('threads')
# Runtime registration of the four licensed brand faces (UrTheme.cpp):
# FcConfigAppFontAddFile against the default config, before the Pango font
# map first snapshots it. GUI only — the daemon renders no text.
fontconfig = dependency('fontconfig', required : get_option('gui'))

# The release version -> UR_APP_VERSION in both binaries: urnetworkd reports
# it as daemon_version in the control hello (the value the GUI's "daemon out
# of date" state names), the GUI registers devices under it. The pipeline
# passes -Dapp_version=$VERSION; the default is a dev sentinel.
version_args = ['-DUR_APP_VERSION="' + get_option('app_version') + '"']

# Developer switch and previews for the sidecar shell: only in a build with no
# release version, unless asked for (meson_options.txt).
developer_shell = get_option('developer_shell').disable_auto_if(
    get_option('app_version') != '0.0.0').allowed()
developer_shell_args = developer_shell ? ['-DUR_DEVELOPER_SHELL'] : []

# The build's distribution -> UR_DISTRIBUTION in both binaries, which report it
# in their client info (NetworkSpaceConfig.hpp UrDistribution). The packaging
# passes -Ddistribution, as it passes the version; the default is linux, a
# build whose package is not known.
distribution_args = ['-DUR_DISTRIBUTION="' + get_option('distribution') + '"']

# Localization (GNOME convention: gettext via glib's i18n). po/ is generated
# from the canonical localization store (localizations/keys/*.yaml, `npm run
# gen`) — msgid is the english source, msgctxt the store key id — and is never
# hand-edited. po/meson.build compiles po/<locale>.po into
# <localedir>/<locale>/LC_MESSAGES/urnetwork.mo and installs it; src/I18n.hpp
# does the lookups; main.cpp binds the domain to the two defines below.
i18n = import('i18n')
gettext_package = 'urnetwork'
# localedir is a builtin option ('share/locale' by default), and the `/` join
# keeps an absolute override intact.
localedir = get_option('prefix') / get_option('localedir')
i18n_args = [
  '-DGETTEXT_PACKAGE="' + gettext_package + '"',
  '-DUR_LOCALEDIR="' + localedir + '"',
]

# Vendored cgo SDK, per arch (fetch-deps.sh unzips URnetworkSdkLinux.zip here).
sdk_arch = get_option('sdk_arch')
sdk_root = meson.project_source_root() / 'third_party' / 'urnetwork-sdk' / sdk_arch
# is_system: the generated urnetwork_sdk.hpp is third-party (a Go->C++ binding), and
# with warning_level=2 GCC 13+ flags its members that share a name with their type
# (e.g. std::optional<BlockOverride> BlockOverride) as -Wchanges-meaning, an error by
# default. A system include suppresses its warnings; also disable the diagnostic
# explicitly where the compiler supports it (MSVC on Windows has no such warning).
sdk_inc  = include_directories('third_party' / 'urnetwork-sdk' / sdk_arch, is_system : true)
cpp = meson.get_compiler('cpp')
exhaustive_switch_args = cpp.get_supported_arguments('-Werror=switch')
# Existence check at configure time (a missing vendored SDK must fail here,
# not with a link error later).
sdk_found = cpp.find_library('URnetworkSdk', dirs : sdk_root)
# ...but LINK it via -L/-l, not by the absolute path find_library hands back.
# The vendored libURnetworkSdk.so carries NO SONAME, so whatever the link line
# names is what lands in DT_NEEDED verbatim: with an absolute path, the
# installed binary asks the loader for the BUILD-machine path, which does not
# exist on the user's machine, and the loader never consults rpath at all --
# the daemon fails to exec with "error while loading shared libraries".
# Measured on Ubuntu 22.04: absolute path -> NEEDED
# "/build/third_party/.../libURnetworkSdk.so"; -L + -l -> NEEDED
# "libURnetworkSdk.so", which then resolves through install_rpath ($ORIGIN for
# the daemon, $ORIGIN/../lib for the GUI in the AppDir).
sdk_lib = declare_dependency(dependencies : sdk_found,
                             link_args : ['-L' + sdk_root, '-lURnetworkSdk'])
sdk_warn_args = cpp.get_supported_arguments('-Wno-changes-meaning', '-Wno-error=changes-meaning')
# GCC 11/12 (Ubuntu 22.04) predate -Wchanges-meaning: there the same construct
# is a HARD ERROR that -isystem does not suppress, so the options probed above
# do not exist and the SDK header will not compile at all. -fpermissive
# downgrades it. Scoped to exactly that case -- never applied to GCC 13+ or
# clang, where the targeted -Wno- option does the job. This is what keeps a
# 22.04 daemon build possible, which is what keeps the glibc floor low
# (measured: 22.04 -> GLIBC_2.34, 24.04 -> GLIBC_2.38; see glibc_floor).
if sdk_warn_args.length() == 0 and cpp.get_id() == 'gcc'
  sdk_warn_args = cpp.get_supported_arguments('-fpermissive')
endif

# Runtime data (currently the provider globe's world-110m.json land outlines).
# src/ProviderGlobe.cpp resolves the asset as $APPDIR + UR_PKGDATADIR first (the
# AppImage runtime sets APPDIR), then UR_PKGDATADIR itself for a normal install,
# then ./assets for running straight out of a build tree.
pkgdatadir = get_option('prefix') / get_option('datadir') / 'urnetwork'
pkgdata_args = ['-DUR_PKGDATADIR="' + pkgdatadir + '"']

# Embedded Stripe checkout (src/UpgradeSheet.cpp): WebKitGTK for GTK4
# (webkitgtk-6.0 — NOT webkit2gtk-4.x, which is the GTK3 series). Deliberately
# a soft dependency: when the dev package is missing the app still builds,
# without the webview, and the upgrade sheet falls back to the hosted checkout
# in the system browser — a payment path must never hard-fail on a library.
# Ubuntu 24.04 ships it as libwebkitgtk-6.0-dev.
webkit = dependency('webkitgtk-6.0', required : false)
webkit_args = []
gui_deps = [gtkmm, adwaita, libsecret, libsoup, libcrypto, gio, gio_unix, json, threads, sdk_lib]
if webkit.found() and build_gui
  gui_deps += webkit
  webkit_args = ['-DUR_HAVE_WEBKIT']
endif

# QR DECODING for the extender import screen (connect/EXTENDER.md K8: "Windows
# and linux: the code renders through a vendored single-file encoder, import
# reads an image file through zxing-cpp plus pasted text, no camera").
#
# GUI-ONLY, and required exactly when the GUI is: with -Dgui=enabled (the
# AppImage and Flatpak builds) a missing zxing-cpp is a hard configure error,
# so the import screen can never ship silently half-working. A GTK-less or
# `auto` build without it still compiles -- the "choose image file" button is
# then absent and the pasted-text path, which needs no library at all, carries
# the whole feature.
#
# >= 2.2 for ReaderOptions (2.1 called it DecodeHints). Ubuntu 24.04 and
# Fedora 40 ship 2.2.1; the Flatpak builds 3.x from source, and
# src/QrDecode.hpp compiles against both. The pkg-config module is `zxing`,
# which is what zxing-cpp installs.
# ENCODING is NOT this dependency: it is the vendored MIT single-file
# app/third_party/qrcodegen (see its README for why it is vendored).
zxing = dependency('zxing', version : '>= 2.2', required : get_option('gui'))
zxing_args = []
if zxing.found() and build_gui
  gui_deps += zxing
  zxing_args = ['-DUR_HAVE_ZXING']
endif

# THE DEVICE CLOCK MESSAGE'S DURATION in full words in the UI language ("2
# hours, 5 minutes"; src/DurationWords.hpp): ICU's unit names and list patterns
# (CLDR), since neither GLib nor GTK formats a duration and the localization
# store holds no unit words. GUI-only, and required exactly when the GUI is, as
# zxing is: ICU is already in the GUI's stack (gtk4's pango and harfbuzz build
# against libicu-dev on Ubuntu 24.04, libxml2 links it under libadwaita's
# appstream, and the GNOME runtime carries it for WebKitGTK), so the AppImage's
# ldd walk bundles what it already bundled. Without it (an `auto` build) the
# message names the duration with the catalog's compact "2h 5m".
# icu-uc beside icu-i18n: the conversions and error names are the common
# library's, and not every icu-i18n.pc pulls it in for the link.
icu = dependency('icu-i18n', required : get_option('gui'))
icu_uc = dependency('icu-uc', required : get_option('gui'))
icu_args = []
if icu.found() and icu_uc.found() and build_gui
  gui_deps += [icu, icu_uc]
  icu_args = ['-DUR_HAVE_ICU']
endif

# The vendored QR encoder's header (app/third_party/qrcodegen). is_system for
# the same reason the SDK header is: it is upstream code kept verbatim, and a
# local warning policy must never become a reason to patch it.
qrcodegen_inc = include_directories('third_party' / 'qrcodegen', is_system : true)

# Optional WalletConnect Cloud project id -> src/Config.hpp (kWalletConnectProjectId).
# Used by the Bittensor WalletConnect wallet on the ur.io bittensor-connect page.
# Empty is valid and is the default: the page then uses its own id. Keeps the id
# out of the source tree, the way android (local.properties) and apple
# (Info.plist) do it.
wc_project_id = get_option('walletconnect_project_id')
wc_args = []
if wc_project_id != ''
  wc_args = ['-DUR_WALLETCONNECT_PROJECT_ID="' + wc_project_id + '"']
endif

if build_gui
  gui_deps += fontconfig
endif

# ---- urnetwork: the unprivileged GUI ---------------------------------------
# No Tunnel.cpp any more — the tun/IoLoop moved to urnetworkd; the GUI holds a
# DeviceRemote plus the control client.
#
# INSTALLED AS `urnetwork-gui`, NOT `urnetwork`. Three constraints meet here:
#   * MIGRATION.md reserves /usr/bin/urnetwork for the daemon package's
#     launcher SCRIPT (workstream B owns it), so the binary must not take it;
#   * `urnetwork-gui` on $PATH is the launcher's own last-resort fallback, so
#     the name is already part of the contract;
#   * workstream B's make-appimage.sh stages the GUI from this tree at
#     usr/bin/urnetwork-gui (overridable via UR_GUI_BIN).
# Installing it here is safe for the daemon package: B's assemble_daemon_root
# copies an explicit file list out of the staging tree (never all of
# usr/bin), so the GUI binary cannot leak into the .deb/tarball — "the
# AppImage is never packaged" still holds.
# the five-section shell and its areas: sidecar_sources and sidecar_test_sources
subdir('src/sidecar')
if build_gui
gui = executable('urnetwork-gui',
  sources : [
    'src/main.cpp',
    'src/StartupFailure.cpp',
    'src/QuitQuestion.cpp',
    'src/SingleInstance.cpp',
    'src/ControlClient.cpp',
    'src/RpcSessionStore.cpp',
    'src/SecretServiceRpcSessionStore.cpp',
    'src/SdkHost.cpp',
    'src/ConnectCommandQueue.cpp',
    'src/WalletConnect.cpp',
    'src/ExternalLaunch.cpp',
    'src/NativeHost.cpp',
    'src/GuiScope.cpp',
    'src/MainWindow.cpp',
    'src/UrTheme.cpp',
    # the two color schemes: the Appearance setting through libadwaita's style
    # manager, the themed stylesheets, the live switch (ThemePalette.hpp)
    'src/ThemeHost.cpp',
    # the connect options' Advanced editor (owner 2026-12-07), and its speed
    # check's progress rings
    'src/AdvancedSheet.cpp',
    'src/ProgressRing.cpp',
    # the connect page's Optimize row
    'src/OptimizeRow.cpp',
    'src/PaneKit.cpp',
    'src/AccountSignInGate.cpp',
    'src/ReferralRoyalty.cpp',
    'src/ReferralPanel.cpp',
    'src/ReferralsPage.cpp',
    'src/SessionsPage.cpp',
    'src/ApiKeysPage.cpp',
    'src/HomeShell.cpp',
    'src/UrMotion.cpp',
    'src/LoginCarousel.cpp',
    'src/BrandIcons.cpp',
    # the single sign-on stack's shared button (Google, Apple, Microsoft, X)
    'src/SsoButtons.cpp',
    'src/TeamSignInHost.cpp',
    'src/TeamSignInPart.cpp',
    # ...and what the server says of it, while the sign-in screen shows
    'src/SignInMethodsFeed.cpp',
    'src/SeedphraseSheet.cpp',
    'src/ServiceSetup.cpp',
    'src/NetworkServerSheet.cpp',
    'src/ConnectCanvas.cpp',
    'src/ConnectPage.cpp',
    'src/SupportPage.cpp',
    'src/NetworkPage.cpp',
    'src/SettingsPage.cpp',
    'src/VlessSheet.cpp',
    # Settings > Hotspot proxy, the proxy urnetworkd runs for the hotspot's devices
    'src/HotspotProxySheet.cpp',
    'src/UpdateChecker.cpp',
    'src/LicensesSheet.cpp',
    # the bundled release note, opened from Settings > About's App version row
    'src/ReleaseNotesSheet.cpp',
    'src/DeveloperPage.cpp',
    'src/EarningsPage.cpp',
    'src/ProtocolBoard.cpp',
    'src/BittensorWalletChooser.cpp',
    # the one-tap Bittensor key: its Secret Service store, polkit's check, its
    # flow's host, the Key screen and the claim relay (apple BTEASY.md)
    'src/BittensorKeyStore.cpp',
    'src/BittensorKeyAuth.cpp',
    'src/BittensorKeyText.cpp',
    'src/BittensorKeyHost.cpp',
    'src/BittensorKeyScreen.cpp',
    # the one-tap Top 200 spot: its key's Secret Service store, the claim's host
    # and words, and the screens it and Convert to TAO show on
    'src/SnFleetKeyStore.cpp',
    'src/SnFleetClaimWords.cpp',
    'src/SnFleetClaimHost.cpp',
    'src/SnFleetClaimScreen.cpp',
    'src/BittensorConvertScreen.cpp',
    'src/ClaimRelay.cpp',
    'src/Top200SignSheet.cpp',
    'src/EmojiTagSheet.cpp',
    'src/AccountPage.cpp',
    'src/GuestConversionSheet.cpp',
    'src/LogTailClient.cpp',
    'src/Tray.cpp',
    # the slow-internet tunnel and the Connect page's pill around it, and the
    # pill stack under the pill: the mode pill, the post-quantum readout and
    # the notice pill of the kill switch and the system stop
    'src/TunnelIndicator.cpp',
    'src/SlowInternetPill.cpp',
    'src/KillSwitchNotice.cpp',
    'src/ConnectPillStack.cpp',
    'src/Ui.cpp',
    'src/Formatters.cpp',
    'src/TransferChart.cpp',
    'src/DemandChart.cpp',
    'src/TransportPresentation.cpp',
    'src/TransportBar.cpp',
    'src/TransportSheet.cpp',
    'src/IpFamilyStatusRow.cpp',
    'src/ExtenderPanel.cpp',
    'src/ExtenderSection.cpp',
    'src/ControlDohSection.cpp',
    'src/ConnectionRegionSheet.cpp',
    'src/ExtenderShareSheet.cpp',
    'src/ExtenderImportSheet.cpp',
    # the vendored MIT QR encoder behind the extender share code
    'third_party/qrcodegen/qrcodegen.cpp',
    'src/PostQuantumIdentity.cpp',
    'src/ContractsSheet.cpp',
    'src/LocationsSheet.cpp',
    'src/SplitRulesSheet.cpp',
    'src/AppSplitSheet.cpp',
    'src/AppLaunchers.cpp',
    'src/ExcludeLauncher.cpp',
    'src/DnsSheet.cpp',
    'src/SubscriptionBalance.cpp',
    'src/ClientEvents.cpp',
    # in-app re-engagement: the connection reminder, the welcome-back sheet
    # and the auto-connect offer, over the sdk's rules (ReengageHost.hpp)
    'src/ReengageHost.cpp',
    'src/WelcomeBackSheet.cpp',
    # a crash of the app: the record of one in its own code, and the question at
    # the next start whether to send it
    'src/NativeCrashHandler.cpp',
    'src/CrashReportPrompt.cpp',
    'src/OfferCard.cpp',
    'src/UsageBar.cpp',
    'src/RedeemCodeSheet.cpp',
    # the device list behind the client limit notice and Settings > Device
    'src/ManageDevicesSheet.cpp',
    'src/DataInfoSheet.cpp',
    'src/PlanChangeSheet.cpp',
    'src/UpgradeSheet.cpp',
    # the payment-method toggle and the native crypto invoice
    'src/PaymentMethodRow.cpp',
    'src/CryptoInvoiceView.cpp',
    'src/CryptoInvoiceHost.cpp',
    'src/Onboarding.cpp',
    'src/PlanPicker.cpp',
    'src/SkipTrialButton.cpp',
    'src/ProCelebration.cpp',
    'src/AuthViews.cpp',
    'src/ReferralCodeBox.cpp',
    'src/GlobeGeometry.cpp',
    'src/WorldTopology.cpp',
    'src/ProviderLocationRow.cpp',
    'src/ProviderGlobe.cpp',
    'src/ProviderLocationsSheet.cpp',
    'src/LocationOverrideState.cpp',
    'src/LocationOverride.cpp',
    'src/LocationOverrideGuide.cpp',
    # the device clock message's duration in full words (DurationWords.hpp)
    'src/DurationWords.cpp',
  ] + sidecar_sources,
  include_directories : [include_directories('src'), sdk_inc, qrcodegen_inc],
  dependencies : gui_deps,
  cpp_args : wc_args + i18n_args + webkit_args + zxing_args + icu_args + sdk_warn_args + pkgdata_args +
             version_args + distribution_args + developer_shell_args + exhaustive_switch_args,
  install : true,
  # AppDir layout: usr/bin/urnetwork-gui next to usr/lib/libURnetworkSdk.so
  install_rpath : '$ORIGIN/../lib')

# The Bot's transcript, drawn by the app's own objects on a display; skipped without
# one. The app's main is among them, and the linker gives the program the test's
# __wrap_main in its place.
sidecar_thread_tests = executable('sidecar-thread-tests',
  sources : ['tests/SidecarThreadWidgetTest.cpp', 'tests/SidecarScreenHeaderTest.cpp'],
  objects : gui.extract_all_objects(recursive : false),
  include_directories : [include_directories('src'), sdk_inc, qrcodegen_inc],
  dependencies : gui_deps,
  cpp_args : sdk_warn_args + i18n_args + exhaustive_switch_args,
  link_args : '-Wl,--wrap=main',
  build_rpath : sdk_root,
  install : false)
test('sidecar-thread', sidecar_thread_tests, protocol : 'exitcode', timeout : 90)

# One inset, regular titles and the app's faces on the older pages, measured as laid out.
app_inset_tests = executable('app-inset-tests',
  sources : ['tests/AppInsetTest.cpp'],
  objects : gui.extract_all_objects(recursive : false),
  include_directories : [include_directories('src'), sdk_inc, qrcodegen_inc],
  dependencies : gui_deps,
  cpp_args : sdk_warn_args + i18n_args + exhaustive_switch_args,
  link_args : '-Wl,--wrap=main',
  build_rpath : sdk_root,
  install : false)
test('app-inset', app_inset_tests, protocol : 'exitcode', timeout : 90,
     workdir : meson.current_source_dir())

# Parts of the sidecar's pages that only a display can show, the same way.
sidecar_parts_tests = executable('sidecar-parts-tests',
  sources : ['tests/SidecarPartsTest.cpp'],
  objects : gui.extract_all_objects(recursive : false),
  include_directories : [include_directories('src'), sdk_inc, qrcodegen_inc],
  dependencies : gui_deps,
  cpp_args : sdk_warn_args + i18n_args + exhaustive_switch_args,
  link_args : '-Wl,--wrap=main',
  build_rpath : sdk_root,
  install : false)
test('sidecar-parts', sidecar_parts_tests, protocol : 'exitcode', timeout : 60)

# A sheet that approves only once its text's end was on screen, made the same way.
sidecar_sheet_tests = executable('sidecar-sheet-tests',
  sources : ['tests/SidecarSheetTest.cpp'],
  objects : gui.extract_all_objects(recursive : false),
  include_directories : [include_directories('src'), sdk_inc, qrcodegen_inc],
  dependencies : gui_deps,
  cpp_args : sdk_warn_args + i18n_args + exhaustive_switch_args,
  link_args : '-Wl,--wrap=main',
  build_rpath : sdk_root,
  install : false)
test('sidecar-sheet', sidecar_sheet_tests, protocol : 'exitcode', timeout : 90)

# The pages of Go apps, the same way: the sdk's functions they call are the program's own.
# The values it draws are a developer's build's, so it is there with that alone.
if developer_shell
  sidecar_go_apps_tests = executable('sidecar-go-apps-tests',
    sources : ['tests/SidecarGoAppsWidgetTest.cpp'],
    objects : gui.extract_all_objects(recursive : false),
    include_directories : [include_directories('src'), sdk_inc, qrcodegen_inc],
    dependencies : gui_deps,
    cpp_args : sdk_warn_args + i18n_args + developer_shell_args + webkit_args + zxing_args +
               exhaustive_switch_args,
    link_args : '-Wl,--wrap=main',
    build_rpath : sdk_root,
    install : false)
  test('sidecar-go-apps', sidecar_go_apps_tests, protocol : 'exitcode', timeout : 120)

  # Pages where a person agrees to something for good, drawn from their previews.
  sidecar_pages_tests = executable('sidecar-pages-tests',
    sources : ['tests/SidecarPagesTest.cpp'],
    objects : gui.extract_all_objects(recursive : false),
    include_directories : [include_directories('src'), sdk_inc, qrcodegen_inc],
    dependencies : gui_deps,
    cpp_args : sdk_warn_args + i18n_args + developer_shell_args + webkit_args + zxing_args +
               exhaustive_switch_args,
    link_args : '-Wl,--wrap=main',
    build_rpath : sdk_root,
    install : false)
  test('sidecar-pages', sidecar_pages_tests, protocol : 'exitcode', timeout : 90)

  # The main things, each on its own screen: the press asks the sdk, whose stand-ins are
  # the program's own, and the answer is shown.
  sidecar_press_tests = executable('sidecar-press-tests',
    sources : ['tests/SidecarPressTest.cpp'],
    objects : gui.extract_all_objects(recursive : false),
    include_directories : [include_directories('src'), sdk_inc, qrcodegen_inc],
    dependencies : gui_deps,
    cpp_args : sdk_warn_args + i18n_args + developer_shell_args + webkit_args + zxing_args +
               exhaustive_switch_args,
    link_args : '-Wl,--wrap=main',
    build_rpath : sdk_root,
    install : false)
  test('sidecar-press', sidecar_press_tests, protocol : 'exitcode', timeout : 300)

  # The compute balance's bar: its states, and each place that has one.
  compute_bar_tests = executable('compute-bar-tests',
    sources : ['tests/ComputeBarTest.cpp'],
    objects : gui.extract_all_objects(recursive : false),
    include_directories : [include_directories('src'), sdk_inc, qrcodegen_inc],
    dependencies : gui_deps,
    cpp_args : sdk_warn_args + i18n_args + developer_shell_args + webkit_args + zxing_args +
               exhaustive_switch_args,
    link_args : '-Wl,--wrap=main',
    build_rpath : sdk_root,
    install : false)
  test('compute-bar', compute_bar_tests, protocol : 'exitcode', timeout : 120)
endif
else
  message('gtkmm-4.0/libadwaita-1 not found: building the daemon half only ' +
          '(pass -Dgui=enabled to require the GUI)')
endif

# ---- urnetworkd: the root daemon -------------------------------------------
# gio/glib + json + threads + the SDK. NO gtkmm, NO libadwaita, NO webkit:
# keep it that way — the daemon package installs on servers/headless systems
# without pulling GTK. LocationOverride.cpp rides along for the privileged
# DirectGeoClueWriter (glib-only); ControlClient.cpp only because that file
# also defines the GUI-side DaemonGeoClueWriter's transport, and
# ConnectCommandQueue.cpp only because the GUI's override runs that writer's
# calls on one.
#
# Static libstdc++/libgcc (APPIMAGE.md §10c): libstdc++ is the sharper ABI
# edge than glibc — a daemon built on 24.04 otherwise references
# GLIBCXX_3.4.29 and drags a libstdc++6 version floor along with it. Linking
# them statically drops libstdc++.so.6 and libgcc_s.so.1 from NEEDED
# entirely (measured), so only the glibc floor remains to be declared. Probed,
# because a macOS dev build has no such flags.
daemon_link_args = cpp.get_supported_link_arguments('-static-libstdc++', '-static-libgcc')

host_integration = get_option('host_integration')

if host_integration
executable('urnetworkd',
  sources : [
    'src/daemon/main.cpp',
    'src/daemon/ControlServer.cpp',
    'src/daemon/TunnelHost.cpp',
    'src/daemon/DaemonLog.cpp',
    'src/daemon/ExitSampler.cpp',
    'src/daemon/HostMemory.cpp',
    'src/daemon/NetworkCountryWatcher.cpp',
    'src/daemon/NativeDnsForwarder.cpp',
    'src/daemon/SupportDiagnostics.cpp',
    'src/daemon/GlogFlusher.cpp',
    'src/daemon/ServiceStopFacts.cpp',
    'src/Tunnel.cpp',
    'src/NftRuleset.cpp',
    'src/ControlClient.cpp',
    'src/ConnectCommandQueue.cpp',
    'src/LocationOverride.cpp',
    'src/LocationOverrideState.cpp',
  ],
  include_directories : [include_directories('src'), sdk_inc],
  dependencies : [gio, json, threads, sdk_lib],
  cpp_args : sdk_warn_args + version_args + distribution_args + exhaustive_switch_args,
  link_args : daemon_link_args,
  install : true,
  install_dir : 'lib' / 'urnetwork',
  install_rpath : '$ORIGIN')

# The vendored SDK, next to the daemon (rpath $ORIGIN above). Meson owns this
# placement — the pipeline's fallback copy should never be the real mechanism.
install_data('third_party' / 'urnetwork-sdk' / sdk_arch / 'libURnetworkSdk.so',
             install_dir : 'lib' / 'urnetwork')
else
# GUI-only (Flatpak): no daemon to sit beside, so the SDK goes to the libdir
# root — which is exactly what the GUI's install_rpath '$ORIGIN/../lib'
# resolves to from bindir. Same file, one directory up.
install_data('third_party' / 'urnetwork-sdk' / sdk_arch / 'libURnetworkSdk.so',
             install_dir : get_option('libdir'))
endif

# ---- installed data (paths are normative — MIGRATION.md's table) -----------
#
# SOURCED FROM packaging/, NOT from a copy under src/. These files are shared
# with the packaging assembly (linux/packaging/lib/common.sh copies static
# integration files straight out of app/packaging/), so a second copy under
# src/dist/ meant meson installed one version while the .deb and the tarball
# shipped another. They had already diverged — the two urnetworkd.service files
# disagreed on Type=notify vs Type=exec and on the network-pre.target ordering
# — so src/dist/ was deleted on 2026-08-05 and packaging/ is the single source.
# Keep it that way: if you add an integration file, add it here only.

# systemd unit: /lib (not /usr/lib/systemd) — in every release's unit load path
if host_integration
install_data('packaging/urnetworkd.service',
             install_dir : '/lib/systemd/system')
endif

# polkit action file: the AUTHORITY the daemon gates its privileged verbs with,
# and the reason there is no longer a group to join or a session to log out of.
#
# SOURCED FROM ../packaging/polkit/, the only integration file that does NOT
# live under app/packaging/. It is owned by the packaging workstream because
# its *presence on disk* is a packaging-level decision, not a build one:
# ControlProtocol.hpp's kPolkitPolicyPath makes the installed file the fallback
# discriminator (present -> polkit is the sole authority; absent -> the legacy
# `urnetwork` group check), so packaging/tarball/install.sh must be free to
# withhold it on a machine that has no polkit at all. Keeping the single source
# next to install.sh and packaging/lib/common.sh is what keeps that decision in
# one place. Referencing it from here still installs it for `meson install
# --destdir` consumers, so the meson tree and the packaged tree agree.
#
# datadir-relative, NOT the absolute '/usr/share/...' the unit above uses:
# polkit 124+ scans /usr/share, /usr/local/share, /etc and /run action
# directories (measured: `strings` on polkit 127's polkitd), so a --prefix
# /usr/local install landing in /usr/local/share/polkit-1/actions is read
# correctly rather than being wrong. 0644 root:root is enforced by packaging;
# polkit ignores a group- or world-writable action file.
#
# host_integration=false (Flatpak) drops it with the rest: the GUI never calls
# polkit — the daemon does, against a subject the GUI cannot influence.
if host_integration
install_data('..' / 'packaging' / 'polkit' / 'com.bringyour.network.policy',
             install_dir : get_option('datadir') / 'polkit-1' / 'actions')
endif

# desktop file: the filename MUST match main.cpp's app id com.bringyour.network
# (D-Bus activation requires it; APPIMAGE.md §11d)
install_data('packaging/com.bringyour.network.desktop',
             install_dir : get_option('datadir') / 'applications')

# AppStream metadata — required by Flathub, read by GNOME Software / Discover.
# The component id matches the .desktop basename.
#
# THE RELEASE STAMP IS DERIVED, NOT HARDCODED. The release version is
# <YYYY>.<M>.<D>-<run>[-<suffix>]. Nothing used to write it into this file, so
# it sat at whatever was typed last while the pipeline shipped something else —
# and this element is exactly what GNOME Software, KDE Discover and the Flathub
# page display.
#
# The FULL version goes in, suffix and all: appstreamcli 1.0.2 (the version on
# the ubuntu-24.04 image CI validates on) accepts a version like
# "2026.8.16-1020679030-beta" with exit 0, so there is no reason to truncate.
# Truncating would advertise a version that matches no artifact — every other
# consumer of $VERSION (UR_APP_VERSION in both binaries, every package
# filename, the release-asset gates) uses the whole string — and would collapse
# every build of the same UTC day onto one indistinguishable release element.
#
# Only the DATE is derived, from the leading <YYYY>.<M>.<D>.
#
# NB: the .deb, .rpm and tarball do NOT ship this file. packaging/lib/common.sh's
# assemble_daemon_root() copies an explicit whitelist (desktop entry, polkit
# policy, icons) that does not include usr/share/metainfo, and make-appimage.sh
# does not package it either. The Flatpak is the only artifact that installs it,
# which is why -Dapp_version has to reach the Flatpak build.
_appver = get_option('app_version')
_av = _appver.split('-')[0]
_vp = _av.split('.')
if _vp.length() == 3 and _vp[0].to_int() > 2000
  _mm = _vp[1].to_int() < 10 ? '0' + _vp[1] : _vp[1]
  _dd = _vp[2].to_int() < 10 ? '0' + _vp[2] : _vp[2]
  appstream_date = _vp[0] + '-' + _mm + '-' + _dd
else
  # -Dapp_version was not passed (the 0.0.0 dev sentinel). LOUD on purpose: a
  # document saying version="0.0.0" is perfectly valid AppStream, so neither the
  # meson test below nor CI's validate step can catch it — the build log is the
  # only place it can surface. A release build must never take this branch.
  warning('app_version was not set, so the AppStream release stamp will say "' +
          _appver + '". Pass -Dapp_version=<release version> for anything you ' +
          'intend to ship; the store front reads this element.')
  appstream_date = '2026-08-20'
endif

metainfo_xml = configure_file(
  input : 'packaging/com.bringyour.network.metainfo.xml.in',
  output : 'com.bringyour.network.metainfo.xml',
  configuration : {
    'APPSTREAM_VERSION' : _appver,
    'APPSTREAM_DATE' : appstream_date,
  },
)
install_data(metainfo_xml,
             install_dir : get_option('datadir') / 'metainfo')

# Nothing validated this file before, which is how a stale version survived in
# it. appstreamcli is the validator Flathub gates submissions on, so a bad edit
# fails here instead of in review. Optional: not every build host ships it.
appstreamcli = find_program('appstreamcli', required : false)
if appstreamcli.found()
  test('appstream-metainfo', appstreamcli,
       args : ['validate', '--no-net', '--pedantic', metainfo_xml], timeout : 300)
endif

# hicolor icons (Icon=com.bringyour.network in the desktop file)
# Every size is a downscale of ONE 1024x1024 master, so they cannot drift the
# way separately-drawn assets do. Shipping only 48 and 256 meant the shell had
# to upscale for the 64px app grid and the 128/256 HiDPI lookups, which is the
# softness that showed up on a HiDPI desktop.
#
# 512 IS THE CEILING ON PURPOSE. flatpak refuses to export an icon larger than
# 512x512 -- "Image too large (1024x1024). Max. size 512x512" -- and fails the
# whole build at export time. The master is kept at
# packaging/icons/com.bringyour.network-master-1024.png for regenerating these
# and is deliberately not installed; nothing downstream asks for more than 512
# (Flathub renders the store page at up to 512).
foreach size : ['48', '64', '128', '256', '512']
  install_data('packaging/icons/hicolor/' + size + 'x' + size + '/apps/com.bringyour.network.png',
               install_dir : get_option('datadir') / 'icons' / 'hicolor' /
                             (size + 'x' + size) / 'apps')
endforeach

# autostart INERT TEMPLATE: root-owned under /etc/urnetwork/autostart/, where
# no desktop reads it; the GUI symlinks it into ~/.config/autostart atomically
if host_integration
install_data('packaging/autostart/com.bringyour.network.desktop',
             install_dir : '/etc/urnetwork/autostart')
endif

# NetworkManager marking + udev belt: NM must never manage urnet0 (§10c — the
# external-down protection ends the moment the daemon brings the link up)
if host_integration
install_data('packaging/95-urnetwork.conf',
             install_dir : '/etc/NetworkManager/conf.d')
install_data('packaging/85-urnetwork-unmanaged.rules',
             install_dir : '/etc/udev/rules.d')
endif

# tray art (the SNI tray resolves these from the pkgdatadir). slow-1..4 are
# the slow-internet tunnel at each level (TunnelGeometry.hpp at 32 px, white
# on transparent like the rest; tray_policy::IconNameFor picks them).
install_data('assets/urnetwork-tray-disconnected.png',
             'assets/urnetwork-tray-connected.png',
             'assets/urnetwork-tray-provide.png',
             'assets/urnetwork-tray-slow-1.png',
             'assets/urnetwork-tray-slow-2.png',
             'assets/urnetwork-tray-slow-3.png',
             'assets/urnetwork-tray-slow-4.png',
             install_dir : get_option('datadir') / 'urnetwork/icons')

# Natural Earth 110m land outlines (quantized TopoJSON, public domain), decoded
# by src/WorldTopology.cpp for the provider globe. A missing file only costs the
# land layer -- the sphere, graticule and provider dots still draw.
install_data('assets/world-110m.json',
             install_dir : get_option('datadir') / 'urnetwork')

# The bundled release note, which Settings > About's App version row opens
# (src/ReleaseNotesSheet.cpp reads it from the pkgdatadir, assets/ in a build
# tree). The localization store generates it from its release-notes/latest.yaml
# (`npm run gen`); it is never hand-edited. Without this install every packaged
# build would show the version as a plain value that opens nothing.
install_data('assets/release-notes.json',
             install_dir : get_option('datadir') / 'urnetwork')

# The crowned-frog referral mascot (Account's royalty badge). Without this
# install the asset resolves ONLY out of a build tree — every packaged build
# and every AppImage would silently render the badge as a bare sentence.
install_data('assets/ReferralFrog.png',
             install_dir : get_option('datadir') / 'urnetwork')
install_data('assets/UrPerson1.png', 'assets/UrPerson2.png', 'assets/UrPerson3.png',
             install_dir : get_option('datadir') / 'urnetwork')

# Bot's icon while an agent works (src/sidecar/SectionIcon.cpp turns it), from the
# sidecar repo's design/icons. Without this install the spiral stands still.
install_data('assets/bot-busy.png', 'assets/bot-tiny-busy.png',
             install_dir : get_option('datadir') / 'urnetwork')

# The crypto payment row's More coins marks (mmm/BTCPAY.md section 17.6),
# named by the sdk's icon keys. src/BrandIcons.cpp CoinMark reads each file's
# one path from the pkgdatadir (assets/ in a build tree) and draws it with
# GskPath, white at full contrast; without this install every packaged build
# would show the tab's name with no marks.
install_data('assets/coin_tao.svg', 'assets/coin_btc.svg', 'assets/coin_eth.svg',
             'assets/coin_sol.svg',
             install_dir : get_option('datadir') / 'urnetwork/coins')

# The four licensed brand faces (SEPARATELY LICENSED commercial fonts — ABC
# Dinamo + Pangram Pangram, NOT MPL; ship deliberately, per the owner's
# licenses). UrTheme.cpp registers them with fontconfig at runtime; the
# internal family names are normative ("PP NeueBit" has no space in NeueBit).
install_data('assets/fonts/abcgravity_extended.otf',
             'assets/fonts/abcgravity_extra_condensed.otf',
             'assets/fonts/pp_neue_bit_bold.ttf',
             'assets/fonts/pp_neue_montreal_regular.ttf',
             'assets/fonts/pp_neue_montreal_bold.ttf',
             install_dir : get_option('datadir') / 'urnetwork/fonts')

# The login carousel's three brand images (LoginCarousel.cpp clips them to the
# ur globe silhouette; a missing file costs the art, the headline still runs).
install_data('assets/carousel/LoginCarousel1.jpg',
             'assets/carousel/LoginCarousel2.jpg',
             'assets/carousel/LoginCarousel3.jpg',
             install_dir : get_option('datadir') / 'urnetwork/carousel')

# ---- unit tests -------------------------------------------------------------
# The pure-logic modules (orthographic projection math, the TopoJSON decoder,
# the provider row/label helpers, the location-override state machine, the
# transport bar's boundary-tween geometry, the ip family status row's
# counting and ranking, the extender ring geometry, the extender panel's reading of
# ExtenderStatus, the provider extender row's reading of ExtenderProvideStatus
# and the statistics sections' visibility, the compact count and count-rate
# labels, the extender share/import decisions, the reset's owed re-send and its
# call sites, the Settlement v2 tile and its claim sheet's
# progress, the payout consent's states, steps and refusals, the wallet
# bridge's return routing, the dual-stack
# tunnel policy and v6 capture set, the updater's release selection (the one
# official repo, the tag grammar, the own-arch asset and its digest, the
# install-kind probe, the launch throttle), when it asks GitHub again after
# a refusal, what Settings says the last check came to, and its wiring, the
# split-rules
# activity row's search and chips, and its drawing of the sdk's safety-rule
# chip and route-locally offer, the VLESS editor's form,
# visibility rules, settings mapping and messages and the stored network space
# values every space write starts from, the per-app exclusion's slice, rules
# and call sites, what a network peer row connects to, the provider card's idle
# reason, status line, demand histogram and ranking rows, the connect page's
# provide line, fold table and second doors, the activity rows' keyed
# reconcile and filter, the connect inspector's quick actions, the exclusion
# sheet's .desktop parsing, Exec wrapping and launcher copies, the network
# country's operator-code table and default-route rule, the support log's
# lines and their filters, which device carries a feedback's log upload, for
# how long, and the upload in flight off the daemon's main loop, the GUI's own
# log files that ride in it by descriptor over a socketpair, how a launch
# reaches the running instance and how it answers, the user's autostart entry
# behind the startup toggle, the Settings panes' fold and pane A's second
# doors, the bundled release note's reading and the locale it is shown in, and
# the daemon
# control protocol: framing,
# version
# negotiation in both directions, SDK-build agreement, peer-credential
# authorization) carry no GTK, libadwaita or SDK dependency on purpose, so this
# binary builds and runs anywhere a C++17 compiler does -- including a
# developer machine that cannot build the app itself.  meson test -C build
# The signed-SHA256SUMS decision is pure (the sdk's check is passed in), so
# its test needs no library.
signature_test_sources = ['tests/UpdateSignatureTest.cpp', 'tests/CheckReleaseTest.cpp']
signature_test_deps = []
# The QR reader's test needs zxing-cpp (src/QrDecode.hpp), likewise.
qr_decode_test_sources = []
qr_decode_test_deps = []
if zxing.found()
  qr_decode_test_sources = ['tests/QrDecodeTest.cpp']
  qr_decode_test_deps = [zxing]
endif
urnetwork_tests = executable('urnetwork-tests',
  sources : [
    'tests/main.cpp',
    'tests/GlobeGeometryTest.cpp',
    'tests/WorldTopologyTest.cpp',
    'tests/ProviderLocationRowTest.cpp',
    'tests/LocationOverrideStateTest.cpp',
    'tests/ControlProtocolTest.cpp',
    'tests/RpcSessionStoreTest.cpp',
    'tests/TunnelPolicyTest.cpp',
    'tests/NativeDnsTest.cpp',
    'tests/TunnelLocalRoutesTest.cpp',
    'tests/BridgeRoutesTest.cpp',
    'tests/LocalRoutesMatrixTest.cpp',
    'tests/EgressWitnessIpv6Test.cpp',
    'tests/TunPrefixRouteTest.cpp',
    'tests/EgressWitnessLogTest.cpp',
    'tests/KillSwitchExceptionCopyTest.cpp',
    'tests/FixedIpSubtitleCopyTest.cpp',
    'tests/IoLoopFdTest.cpp',
    'tests/NetworkServerUtilsTest.cpp',
    'tests/NetworkSpaceBootstrapTest.cpp',
    'tests/NetworkQualityTest.cpp',
    'tests/HealthTest.cpp',
    'tests/InsufficientBalanceNoticeTest.cpp',
    'tests/DataInfoTest.cpp',
    'tests/ConnectBlockedOutOfBalanceTest.cpp',
    'tests/TapSequenceGateTest.cpp',
    'tests/DialogDismissPolicyTest.cpp',
    'tests/DialogDismissWiringTest.cpp',
    'tests/TransportBarGeometryTest.cpp',
    'tests/IpFamilyStatusTest.cpp',
    'tests/ExtenderRingGeometryTest.cpp',
    'tests/ExtenderStatusPresentationTest.cpp',
    'tests/ExtenderProvidePresentationTest.cpp',
    'tests/CountFormatTest.cpp',
    'tests/ExtenderSharePresentationTest.cpp',
    'tests/ExtenderResetTest.cpp',
    'tests/ExtenderResetWiringTest.cpp',
    'tests/ControlDohWiringTest.cpp',
    'tests/ConnectionRegionTest.cpp',
    'tests/ConnectionRegionWiringTest.cpp',
    'tests/PotfilesTest.cpp',
    'tests/TransportStatusPresentationTest.cpp',
    'tests/DaemonUnreachableCopyTest.cpp',
    'tests/ServiceSetupWiringTest.cpp',
    'tests/CheckoutEnvelopeTest.cpp',
    'tests/SsoBridgeTest.cpp',
    'tests/PricePresentationTest.cpp',
    'tests/BalanceCodeRedeemTest.cpp',
    'tests/OnboardingRoutingTest.cpp',
    'tests/OnboardingCheckoutWiringTest.cpp',
    'tests/LeaderboardIndicatorTest.cpp',
    'tests/CheckoutCrashRouteTest.cpp',
    'tests/CheckoutSessionModeTest.cpp',
    'tests/CheckoutBridgeErrorTest.cpp',
    'tests/PayWebViewOriginWiringTest.cpp',
    'tests/ServerRefusalTextTest.cpp',
    'tests/AccountCodeTextTest.cpp',
    'tests/CardPaymentReportTest.cpp',
    'tests/UsedBytesWiringTest.cpp',
    'tests/AccountPointsWiringTest.cpp',
    'tests/SkipTrialWiringTest.cpp',
    'tests/StripeTrialDaysWiringTest.cpp',
    'tests/SolanaBridgeErrorTest.cpp',
    'tests/SnPayoutPresentationTest.cpp',
    'tests/SnClaimStatusTest.cpp',
    'tests/SnClaimStatusWiringTest.cpp',
    'tests/EpochShareWiringTest.cpp',
    'tests/SnLedgerPresentationTest.cpp',
    'tests/NetworkConsentTest.cpp',
    'tests/BittensorKeyPlatformTest.cpp',
    'tests/BittensorKeyWiringTest.cpp',
    'tests/SnFleetKeyRulesTest.cpp',
    'tests/SnFleetClaimTextTest.cpp',
    'tests/SnFleetReminderTest.cpp',
    'tests/BittensorConvertTextTest.cpp',
    'tests/SnFleetClaimWiringTest.cpp',
    'tests/WalletBridgeRouteTest.cpp',
    'tests/BittensorWalletFlowTest.cpp',
    'tests/ManageSubscriptionTest.cpp',
    'tests/LicensesPresentationTest.cpp',
    'tests/EarningsPageTeardownTest.cpp',
    'tests/GuestAccountTest.cpp',
    'tests/GuestConversionTest.cpp',
    'tests/GuestPurchaseRefusalWiringTest.cpp',
    'tests/ReleaseSelectionTest.cpp',
    'tests/UpdateScheduleTest.cpp',
    'tests/UpdateStatePresentationTest.cpp',
    'tests/UpdateWiringTest.cpp',
    'tests/CatalogLookupTest.cpp',
    'tests/RetiredCliCommandsTest.cpp',
    'tests/ReferralShareTest.cpp',
    'tests/ReferralSdkStateWiringTest.cpp',
    'tests/ReferralWelcomeCopyWiringTest.cpp',
    'tests/ReferralEntryNoteWiringTest.cpp',
    'tests/ReferralDefaultTermsWiringTest.cpp',
    'tests/UsageBarReferralRowTest.cpp',
    'tests/UsageBarDataTest.cpp',
    'tests/VerifySendNoticeTest.cpp',
    'tests/DeleteAccountOutcomeTest.cpp',
    'tests/PasswordSignInTest.cpp',
    'tests/FeedbackSendStateTest.cpp',
    'tests/FeedbackSdkRulesWiringTest.cpp',
    'tests/FastDnsCopyTest.cpp',
    'tests/FastDnsWiringTest.cpp',
    'tests/DnsPresetsPresentationTest.cpp',
    'tests/DnsPresetsWiringTest.cpp',
    'tests/DnsLookupsScrollTest.cpp',
    'tests/DnsMirrorTest.cpp',
    'tests/CountedCopyPluralTest.cpp',
    'tests/RouteLocalOfferWiringTest.cpp',
    'tests/NetworkNameCheckWiringTest.cpp',
    'tests/ReferralCodeFieldTest.cpp',
    'tests/ProUpgradeProvideModeTest.cpp',
    'tests/ProUpgradeReactionTest.cpp',
    'tests/SeekerCopyTest.cpp',
    'tests/SupportContactTest.cpp',
    'tests/CloudProxyLinkTest.cpp',
    'tests/ConfirmationPollGateTest.cpp',
    'tests/BalanceReadGateTest.cpp',
    'tests/AddSignInFlowTest.cpp',
    'tests/AddSignInWiringTest.cpp',
    'tests/UserAuthFieldWiringTest.cpp',
    'tests/DeleteAccountKindWiringTest.cpp',
    'tests/DeleteAccountSubscriptionsWiringTest.cpp',
    'tests/ResendHoldWiringTest.cpp',
    'tests/PasswordLengthWiringTest.cpp',
    'tests/VerifyRefusalKindWiringTest.cpp',
    'tests/SignInErrorWordsWiringTest.cpp',
    'tests/VlessPresentationTest.cpp',
    'tests/PrivateExtenderSaveWiringTest.cpp',
    'tests/ErrorIdInternalTest.cpp',
    'tests/PeerLocationTest.cpp',
    'tests/LocationFeedTest.cpp',
    'tests/BlockedLocationsWiringTest.cpp',
    'tests/LocationsPostQuantumWiringTest.cpp',
    'tests/PostQuantumIdentityRowsWiringTest.cpp',
    'tests/IdentityRowTest.cpp',
    'tests/ToldValueTest.cpp',
    'tests/ReadingOrderTest.cpp',
    'tests/FeedClockTest.cpp',
    'tests/EventGateTest.cpp',
    'tests/ConnectPageRowsWiringTest.cpp',
    'tests/SettingsFeedWiringTest.cpp',
    'tests/FirstValueWiringTest.cpp',
    'tests/IdentityKeyTitleWiringTest.cpp',
    'tests/ProviderIdleReasonTest.cpp',
    'tests/ProviderStatusPresentationTest.cpp',
    'tests/ProviderStatusWiringTest.cpp',
    'tests/ProviderDemandViewWiringTest.cpp',
    'tests/ProvideLifecycleTest.cpp',
    'tests/ProvideLineTest.cpp',
    'tests/ProvideSharePresentationTest.cpp',
    'tests/HotspotProxyPresentationTest.cpp',
    'tests/HotspotProxyDevicesTest.cpp',
    'tests/LegacyHomeRemovedTest.cpp',
    'tests/ConnectActivityRowsWiringTest.cpp',
    'tests/ConnectFoldTest.cpp',
    'tests/ConnectFoldDoorsWiringTest.cpp',
    'tests/KeyedReconcileTest.cpp',
    'tests/ConnectionFilterTest.cpp',
    'tests/QuickActionWiringTest.cpp',
    'tests/SplitRulesSheetWiringTest.cpp',
    'tests/SignOutTest.cpp',
    'tests/SignOutWiringTest.cpp',
    'tests/ProvideWhileDisconnectedWiringTest.cpp',
    'tests/ProviderOnlyStatusWiringTest.cpp',
    'tests/SpeedTestsSwitchWiringTest.cpp',
    'tests/PortMappingSwitchWiringTest.cpp',
    'tests/ExcludeLauncherTest.cpp',
    'tests/AppSplitTest.cpp',
    'tests/AppSplitWiringTest.cpp',
    'tests/NetworkCountryTest.cpp',
    'tests/NetworkCountryWiringTest.cpp',
    'tests/DiagnosticLinesTest.cpp',
    'tests/DiagnosticLogWiringTest.cpp',
    'tests/LogUploadTest.cpp',
    'tests/LogUploadWiringTest.cpp',
    'tests/PassedLogFilesTest.cpp',
    'tests/DeveloperExitPresentationTest.cpp',
    'tests/InstanceHandoverTest.cpp',
    'tests/InstanceHandoverWiringTest.cpp',
    'tests/LaunchAtStartupTest.cpp',
    'tests/LaunchAtStartupWiringTest.cpp',
    'tests/Utf8TruncateTest.cpp',
    'tests/ControlReplyWiringTest.cpp',
    'tests/DaemonInstanceGuardTest.cpp',
    'tests/DaemonTextFileTest.cpp',
    'tests/DaemonSelfPathTest.cpp',
    'tests/DaemonPrintedCommandsWiringTest.cpp',
    'tests/DaemonDiagnoseTest.cpp',
    'tests/LogTailWiringTest.cpp',
    'tests/ApiAuthorizationWiringTest.cpp',
    'tests/DaemonCrashOutputTest.cpp',
    'tests/TunnelHostLockWiringTest.cpp',
    'tests/GlogFlushWiringTest.cpp',
    'tests/TunnelWatchdogTest.cpp',
    'tests/DeadTunnelWiringTest.cpp',
    'tests/FailsafeNoticeTest.cpp',
    'tests/FailsafeNoticeWiringTest.cpp',
    'tests/KillSwitchNoticeTest.cpp',
    'tests/KillSwitchNoticeWiringTest.cpp',
    # the Connect page's pill stack (owner 2026-12-21): the rows it draws from
    # the sdk's pills, and the page's inputs, mode switch and toast
    'tests/ConnectPillStackPresentationTest.cpp',
    'tests/ConnectPillStackWiringTest.cpp',
    'tests/ThemePaletteTest.cpp',
    'tests/ThemeWiringTest.cpp',
    'tests/AdvancedPresentationTest.cpp',
    'tests/AdvancedWiringTest.cpp',
    # the Optimize row: what it draws of the sdk's snapshot, and its
    # controller, place and tap
    'tests/OptimizePresentationTest.cpp',
    'tests/OptimizeWiringTest.cpp',
    'tests/FailsafeOutOfBalanceTest.cpp',
    'tests/FailsafeClientLimitTest.cpp',
    # connected traffic is held until a provider is available (owner rule
    # 2026-12-16): the watch's hold and reconnects, the start's destination,
    # and the app's words for the wait
    'tests/HoldTrafficTest.cpp',
    'tests/HoldTrafficWiringTest.cpp',
    'tests/HoldTrafficRulesetTest.cpp',
    # an administrator's stop of urnetworkd lifts the kill switch's floor
    # (owner decision 2026-12-18): the stop's facts, the landing and the notice
    'tests/ServiceStopTest.cpp',
    'tests/SystemStopWiringTest.cpp',
    'tests/ConnectStartHoldTest.cpp',
    'tests/ConnectingStatusTest.cpp',
    # the device clock message (owner 2026-12-18, "Server-clock offset + tell
    # the user"): its turn handling, its duration and words, the desktop's
    # date and time settings, and its sdk, window, page, tray and daemon call
    # sites
    'tests/DeviceClockTest.cpp',
    'tests/DeviceClockWiringTest.cpp',
    'tests/ClientLimitNoticeTest.cpp',
    'tests/ClientLimitWiringTest.cpp',
    'tests/SessionLimitNoticeTest.cpp',
    'tests/ProFeaturesNoticeTest.cpp',
    'tests/ProFeaturesWiringTest.cpp',
    'tests/ManageDevicesPresentationTest.cpp',
    'tests/ManageDevicesWiringTest.cpp',
    'tests/NetworkMenuPresentationTest.cpp',
    'tests/NetworkMenuWiringTest.cpp',
    'tests/TeardownOrderWiringTest.cpp',
    'tests/SelfRestartTest.cpp',
    'tests/SelfRestartWiringTest.cpp',
    'tests/RestartPaceTest.cpp',
    'tests/DaemonRunsTest.cpp',
    'tests/SettingsFoldTest.cpp',
    'tests/SettingsFoldDoorsWiringTest.cpp',
    'tests/StatusStripWiringTest.cpp',
    'tests/LocationSelectionTest.cpp',
    'tests/ConnectFunnelWiringTest.cpp',
    'tests/RowConnectCoalescerTest.cpp',
    'tests/ShellLayoutTest.cpp',
    # the sidecar's shell: its connection and controller holder, its navigation
    # and windowed lists, and the kit's rules on the vectors every app shares
    'tests/SidecarStateTest.cpp',
    'tests/SidecarNavigationTest.cpp',
    'tests/SidecarKitTest.cpp',
    'tests/AppStyleTest.cpp',
    'tests/ControlLookTest.cpp',
    # reads every source of the sidecar for text for the screen that leaves it
    'tests/SidecarPlainTextTest.cpp',
    'tests/StatusStripPresentationTest.cpp',
    'tests/ConnectionHealthWiringTest.cpp',
    'tests/DaemonStatusPollWiringTest.cpp',
    'tests/BrowserSignInGateTest.cpp',
    'tests/TrayPolicyTest.cpp',
    'tests/TrayNetworkMenuTest.cpp',
    'tests/TrayNetworkMenuWiringTest.cpp',
    'tests/AccountPlanRowsTest.cpp',
    'tests/AppPrefsTest.cpp',
    'tests/WindowGeometryTest.cpp',
    'tests/SeedphraseInputWiringTest.cpp',
    'tests/StartupFailureTest.cpp',
    'tests/LocationRowNameTest.cpp',
    'tests/LocationsSheetWiringTest.cpp',
    'tests/CopyTextButtonWiringTest.cpp',
    'tests/DisplayTextTest.cpp',
    'tests/NetworkQuickPickTest.cpp',
    'tests/ProvideModeGlyphTest.cpp',
    'tests/EarningsRankingWiringTest.cpp',
    'tests/EarningsOneColumnWiringTest.cpp',
    'tests/DeveloperActionsWiringTest.cpp',
    'tests/RevealBreadcrumbsWiringTest.cpp',
    'tests/HomeEntranceWiringTest.cpp',
    'tests/ConnectCanvasRimWiringTest.cpp',
    'tests/PlanPickerWiringTest.cpp',
    'tests/ClientInfoWiringTest.cpp',
    'tests/ServerSignOutWiringTest.cpp',
    'tests/GlyphPathTest.cpp',
    'tests/AccountRowIconsTest.cpp',
    'tests/RelativeTimeSpanTest.cpp',
    'tests/SessionsPresentationTest.cpp',
    'tests/SessionsBindingTest.cpp',
    'tests/SessionsWiringTest.cpp',
    'tests/ApiKeysPresentationTest.cpp',
    'tests/ApiKeysBindingTest.cpp',
    'tests/KeyedFlowTest.cpp',
    'tests/ApiFailureTextTest.cpp',
    'tests/SignUpWiringTest.cpp',
    'tests/SignUpRetryPolicyTest.cpp',
    'tests/EmailChangeFlowTest.cpp',
    'tests/WalletDisconnectFlowTest.cpp',
    'tests/ClaimNowFailureTest.cpp',
    'tests/CheckoutCallFailureTest.cpp',
    'tests/AuthCodeFailureTest.cpp',
    'tests/ProductUpdatesFailureTest.cpp',
    'tests/RecoveryPhraseNoticeTest.cpp',
    'tests/SignInMethodFailureTest.cpp',
    'tests/ApiKeysWiringTest.cpp',
    'tests/ProtocolBoardPresentationTest.cpp',
    'tests/ProtocolBoardBindingTest.cpp',
    'tests/ProtocolBoardWiringTest.cpp',
    'tests/LeaderboardSdkFlagsWiringTest.cpp',
    'tests/Top200BindingTest.cpp',
    # the sdk storage stays out of backups (owner 2026-12-18)
    'tests/StorageBackupTest.cpp',
    'tests/ConnectCommandQueueTest.cpp',
    'tests/ConnectTapStateTest.cpp',
    'tests/QuitSequenceTest.cpp',
    'tests/EditorSafetyWiringTest.cpp',
    'tests/MainReadTest.cpp',
    'tests/NativeCrashRecordTest.cpp',
    'tests/NativeCrashHandlerTest.cpp',
    'tests/CrashReportWiringTest.cpp',
    'tests/CryptoPayTest.cpp',
    'tests/CryptoPayWiringTest.cpp',
    'tests/PaymentPastDueTest.cpp',
    'tests/SubscriptionStateTest.cpp',
    'tests/PlanChangeTest.cpp',
    'tests/TrialQuestionTest.cpp',
    'tests/TrialReminderTest.cpp',
    'tests/SlowInternetTest.cpp',
    'tests/SlowInternetWiringTest.cpp',
    'tests/SuspendClockTest.cpp',
    'tests/LowDataWarningWiringTest.cpp',
    'tests/ReleaseNotesTest.cpp',
    'tests/ReleaseNotesWiringTest.cpp',
    'tests/DataPlanAlertsTest.cpp',
    'tests/GuiExemptionTest.cpp',
    'tests/ExternalLaunchTest.cpp',
    'tests/LogTextTest.cpp',
    'src/GlobeGeometry.cpp',
    'src/WorldTopology.cpp',
    'src/ProviderLocationRow.cpp',
    'src/LocationOverrideState.cpp',
    'src/RpcSessionStore.cpp',
    'src/ExcludeLauncher.cpp',
    'src/ConnectCommandQueue.cpp',
    # the daemon's nftables ruleset, rendered by the local routes tests
    'src/NftRuleset.cpp',
    # the crash handler, run for real in children of the test
    'src/NativeCrashHandler.cpp',
    # the crypto invoice's QR (src/PaymentQr.hpp), encoded by the tests too
    'third_party/qrcodegen/qrcodegen.cpp',
  ] + sidecar_test_sources + signature_test_sources + qr_decode_test_sources,
  include_directories : [include_directories('src', 'tests'), qrcodegen_inc],
  dependencies : [json] + signature_test_deps + qr_decode_test_deps,
  cpp_args : ['-DUR_ASSETS_DIR="' + meson.project_source_root() / 'assets' + '"',
              # CatalogLookupTest reads every GUI source, po/urnetwork.pot and
              # po/linux-keys.txt: each string looked up must be an entry of the
              # generated catalog, and its key tagged linux in the store.
              # TunnelPolicyTest reads Tunnel.cpp to prove the dual-stack guard
              # still has a caller. A predicate with no call site is this
              # project's most-repeated defect, and it is invisible to a test
              # that only exercises the predicate. It reads the per-app
              # exclusion's call sites, its launcher (../packaging) and
              # ../../packaging/lib/common.sh the same way.
              # TunnelLocalRoutesTest reads the route install the same way, and
              # NftRuleset.cpp and the sibling sdk's tunnel_local_routes.go: the
              # lan permits and the capture routes come from the one table of
              # local destinations, the sdk's.
              # EarningsPageTeardownTest reads EarningsPage.cpp the same way:
              # its destructor must touch no widget (issue #13).
              # PotfilesTest reads every source and po/POTFILES.in the same way.
              # RetiredCliCommandsTest reads po/ the same way.
              # FastDnsWiringTest reads the DNS surfaces and po/en.po the same way.
              # DnsPresetsPresentationTest reads po/en.po, and DnsPresetsWiringTest the DNS
              # sheet's, the connect page's and SdkHost's call sites, the same way.
              # CountedCopyPluralTest reads the counted-copy surfaces and po/ the same way.
              # ErrorIdInternalTest reads every source the same way: the C ABI's
              # internal error id has one source, the SDK header.
              # ExtenderResetWiringTest reads the reset's daemon, client, host, section and
              # page call sites the same way.
              # QrDecodeTest reads the import sheet's decode the same way.
              # ProviderStatusWiringTest reads SdkHost.cpp, EarningsPage.cpp and
              # po/en.po the same way.
              # ProvideWhileDisconnectedWiringTest reads the provider-only device's
              # daemon and GUI call sites the same way, and
              # ProviderOnlyStatusWiringTest its statistics and settings call sites.
              # ProvideLineTest reads the connect page's provide line the same way.
              # ProvideSharePresentationTest reads the connect page's sharing limits
              # and SdkHost's share status listener the same way.
              # HotspotProxyPresentationTest reads the daemon's proxy start, SdkHost's
              # hotspot proxy accessors and the window's and Settings' call sites the
              # same way, and HotspotProxyDevicesTest the devices' controller, writes,
              # sheet, dialogs and join notification.
              # LegacyHomeRemovedTest reads the window, the shell and the build lists
              # the same way: the legacy home stays gone and every page is reachable.
              # ConnectActivityRowsWiringTest reads the connect page's ip family row
              # and extender panel, and their host feed, the same way.
              # QuickActionWiringTest reads the quick actions' host writers, press,
              # row menu and toast the same way.
              # SplitRulesSheetWiringTest reads the split rules sheet's search, chips and
              # row buttons the same way.
              # OptimizeWiringTest reads the connect page's Optimize row, its controller
              # and the window's hand-on of its event the same way.
              # ConnectFoldDoorsWiringTest reads the connect page's second doors the same
              # way.
              # SignOutWiringTest reads SdkHost, the health poll and the pages' sign-out
              # resets the same way.
              # ExcludeLauncherTest reads the exclusion sheet and its Settings row the same way.
              # AppSplitWiringTest reads per-app exclusion's availability: the daemon's probe
              # and status, the health poll, the Settings row and the sheet, the same way.
              # NetworkCountryWiringTest reads the network country's watcher and its daemon and
              # GUI call sites the same way, and DiagnosticLogWiringTest the support log's.
              # LogUploadWiringTest reads the log upload's daemon and GUI call sites the same way.
              # StorageBackupTest reads main.cpp's launch the same way.
              # DeveloperExitPresentationTest reads DeveloperPage.cpp and po/ the same way.
              # InstanceHandoverWiringTest reads the launch's call sites in main.cpp and
              # SingleInstance.cpp, the autostart entry and the launcher the same way.
              # LaunchAtStartupWiringTest reads the startup toggle's Settings and launch call
              # sites, meson.build and ../../packaging/lib/common.sh the same way.
              # ControlReplyWiringTest reads the daemon's reply sends and log ring the same way.
              # DaemonInstanceGuardTest reads the daemon's start and revert paths the same way.
              # DaemonTextFileTest reads the daemon's whole-file readers the same way.
              # DaemonPrintedCommandsWiringTest reads every source's string literals,
              # the egress refusal, --diagnose, --help and ../packaging/urnetworkd.service
              # the same way.
              # LogTailWiringTest reads the log_tail client and the daemon's handler the same way.
              # ApiAuthorizationWiringTest reads SdkHost's device teardowns the same way.
              # DaemonCrashOutputTest reads ../packaging/urnetworkd.service the same way.
              # TunnelHostLockWiringTest reads TunnelHost's opMutex_ locks the same way.
              # GlogFlushWiringTest reads the daemon's glog flushes the same way.
              # DeadTunnelWiringTest reads the dead-tunnel failsafe's daemon call sites the
              # same way, and FailsafeNoticeWiringTest its health poll and connect page.
              # HoldTrafficWiringTest reads the bring-up's destination, the failsafe's
              # hold, the sampler's reconnect, the start_tunnel verb's halves and the
              # app's start and held line the same way.
              # ConnectingStatusTest reads the daemon's connecting publish, the status
              # strip's Routes field and the kill switch line's call sites the same way.
              # DeviceClockWiringTest reads the device clock message's window, host,
              # page, tray and daemon call sites, meson.build and po/ the same way.
              # ConnectStartHoldTest reads the daemon's connect hold, its failed-start
              # landing and hold_connect's dispatch, and the window's and SdkHost's
              # start gate hold and release, the same way.
              # KillSwitchNoticeWiringTest reads the kill switch notice's Connect page,
              # widget and pill call sites, and the kill switch's defaults in SdkHost
              # and the daemon, the same way.
              # ConnectPillStackWiringTest reads the pill stack's Connect page call
              # sites, its widget, the toast, meson.build and po/ the same way.
              # TunPrefixRouteTest reads Tunnel::Configure's address steps and the
              # egress witness's tun-counter refusal the same way.
              # EgressWitnessLogTest reads the tun counter's rule, its load retry, the
              # refusal and the stop that carries it, and the window, the same way.
              # TeardownOrderWiringTest reads TunnelHost's teardowns the same way.
              # SystemStopWiringTest reads the daemon's stop, the landing, the package
              # scripts' update stops and the app's system stop notice the same way.
              # SelfRestartWiringTest reads the daemon's self-restart and the unit the same way.
              # RestartPaceTest reads the unit's restart pace and the daemon's reset of
              # systemd's restart count the same way.
              # DaemonRunsTest reads the health poll's report of the daemon's runs, the
              # host's backoff calls, the connect page's line and po/ the same way.
              # StatusStripWiringTest reads the status strip's writers in MainWindow.cpp
              # and ConnectPage.cpp the same way.
              # LocationSelectionTest reads the location rows' pages the same way.
              # ConnectFunnelWiringTest reads the connect gestures' window and host call
              # sites the same way.
              # RowConnectCoalescerTest reads the row clicks' host and window call sites
              # the same way.
              # ShellLayoutTest reads the signed-in shell's layout the same way.
              # StatusStripPresentationTest reads the status strip's fields and their
              # writer the same way.
              # ConnectionHealthWiringTest reads the degrade hold's host and page call
              # sites the same way.
              # DaemonStatusPollWiringTest reads the health poll's window and host halves
              # the same way.
              # BrowserSignInGateTest reads the browser sign-ins' window call sites the
              # same way.
              # SsoBridgeTest reads the single sign-on stack's host, window, button,
              # stylesheet, deep-link and create page call sites, and where a refused
              # sso sign-in's words reach each screen, the same way, and
              # AddSignInWiringTest the add sheet's.
              # ReferralCodeFieldTest reads the sign-up referral code box, the
              # create page's create call and the host the same way.
              # TrayPolicyTest reads the tray's watcher and the window's close and
              # reachability the same way.
              # TrayNetworkMenuWiringTest reads the network menu's main.cpp and
              # SdkHost halves the same way.
              # AccountPlanRowsTest reads the Account page's Plan pane the same way.
              # BalanceReadGateTest reads the balance store's read and its deadline the same way.
              # AppPrefsTest reads AppPrefs.hpp's calls into PrefsFile.hpp the same way.
              # WindowGeometryTest reads the window's restore and save and their
              # callers the same way.
              # SeedphraseInputWiringTest reads the seedphrase step the same way.
              # StartupFailureTest reads the failed start's main.cpp branch and its
              # dialog the same way.
              # LocationsSheetWiringTest reads the location chooser's rows, the Network
              # page's row name and their css the same way.
              # ThemeWiringTest reads the theme's start in main.cpp, the themed
              # stylesheets and their host, every source's spans, the Appearance row
              # and its handler, and SdkHost's appearance the same way.
              # AdvancedWiringTest reads the Advanced row, its editor, the profile the
              # sdk builds, the backup pick and SdkHost's advanced accessors the same
              # way.
              # CopyTextButtonWiringTest reads the click-to-copy texts' sheets and their
              # button the same way.
              # DisplayTextTest reads the external names' display sites the same way.
              # NetworkQuickPickTest reads the Network page's best available detail the
              # same way.
              # ProvideModeGlyphTest reads the provide indicators' two pages the same way.
              # EarningsRankingWiringTest reads the own ranking block the same way.
              # DeveloperActionsWiringTest reads the Developer page's action buttons the
              # same way.
              # RevealBreadcrumbsWiringTest reads the window reveal's log lines the same way.
              # HomeEntranceWiringTest reads the root stack's sign-in swap the same way.
              # ConnectCanvasRimWiringTest reads the hero canvas's rim and orbits the same way.
              # PlanPickerWiringTest reads the plan cards and their css the same way.
              # ClientInfoWiringTest reads the GUI's and the daemon's Api adoption
              # the same way.
              # AccountRowIconsTest reads the Account pane's rows, the kit's
              # leading icon and its css the same way.
              # NetworkConsentTest reads the payout consent's section, ports and
              # SDK calls, its host and bridge call sites and po/en.po the same way.
              # RelativeTimeSpanTest reads RelativeTime's words the same way, and
              # SessionsWiringTest the Sessions page, its Account row, the window's
              # navigation and the rail; SessionsPresentationTest reads po/en.po.
              # ApiKeysWiringTest reads the API keys page, its Account row, the
              # window's navigation and the rail the same way;
              # ApiKeysPresentationTest reads po/en.po.
              # KeyedFlowTest reads the Account and Earnings pages' keyed calls
              # the same way; SignUpWiringTest the window's and the sign-up
              # pages' calls of SdkHost's sign-up steps; EmailChangeFlowTest the
              # email change sheet's calls; WalletDisconnectFlowTest the payout
              # wallet disconnect's.
              # ProtocolBoardWiringTest reads the Protocol board, the Earnings
              # page's tabs, panes, Top 200 tile and shared switch, and the
              # stylesheet the same way; ProtocolBoardPresentationTest reads
              # po/en.po.
              # LeaderboardSdkFlagsWiringTest reads the points board's own flags,
              # its controller's opening and closing and the Protocol board the
              # same way.
              # BittensorKeyWiringTest reads the one-tap Bittensor key's store,
              # polkit check, host, Key screen, Earnings, Account and Sessions
              # pages, window, main.cpp, meson.build, po/POTFILES.in, the polkit
              # policy and the Flatpak manifest the same way.
              # SnFleetClaimWiringTest reads the Top 200 spot's key store, host,
              # words and screen, the Convert screen, the Earnings page, the
              # window, SdkHost, main.cpp, meson.build and po/POTFILES.in the
              # same way.
              # CryptoPayWiringTest reads the payment-method row, the crypto
              # invoice and its host, the upgrade sheet, the onboarding, the
              # Account plan pane, the window, meson.build and the Flatpak
              # manifest the same way.
              # PaymentPastDueTest reads the balance store, the window, the
              # Account plan pane, the upgrade sheet's crypto payment and the
              # payment-method row the same way, and every source for the
              # wire's update_payment_url and payment_past_due.
              # PlanChangeTest reads the change to yearly's sheet, the window and
              # the Account plan pane the same way.
              # TrialQuestionTest reads the upgrade sheet, the balance store, the
              # plan picker, the offer card and the onboarding the same way.
              # SubscriptionStateTest reads the balance store's tracker, the
              # window and the Account plan pane the same way, and every source
              # for the balance reads; TrialReminderTest reads the window's
              # reminder, Settings and main.cpp the same way.
              # UsedBytesWiringTest reads the balance store's used data and the
              # pages that print it the same way.
              # CardPaymentReportTest reads the upgrade sheet's card payment
              # report, refusal and web view session, the balance store's
              # confirmation stop and po/ the same way, and every source for
              # WebKit's cookie policy.
              # StripeTrialDaysWiringTest reads the balance store's Stripe trial,
              # the plan picker, the offer card, the onboarding and the upgrade
              # sheet the same way.
              # SkipTrialWiringTest reads the second button, the balance store, the
              # onboarding and the upgrade sheet the same way.
              # SlowInternetWiringTest reads the slow-internet feed's host, window,
              # tray, Connect page and Settings call sites, meson.build and the
              # tray art the same way.
              # SuspendClockTest reads the balance store's, the window's and the
              # updater's clocks the same way.
              # ReadingOrderTest reads the connect reading's host, window and
              # Connect page the same way.
              # LowDataWarningWiringTest reads the low-data warning's host,
              # balance store and window call sites the same way.
              # ProFeaturesWiringTest reads the Pro features notice's window,
              # Connect page and device list call sites and meson.build the same
              # way.
              # ReleaseNotesTest reads the bundled assets/release-notes.json, and
              # ReleaseNotesWiringTest the version row, its sheet, meson.build and
              # po/POTFILES.in the same way.
              # ReferralSdkStateWiringTest reads the balance store's referral
              # controller, the Account and Refer and earn pages, the update
              # referral network sheet, the panel, the royal sheets and the
              # window's celebrations the same way.
              # ReferralWelcomeCopyWiringTest reads the royal welcome panel.
              # ReferralEntryNoteWiringTest reads the sign-up referral code box.
              # ReferralDefaultTermsWiringTest reads the balance store's referral snapshot.
              '-DUR_SRC_DIR="' + meson.project_source_root() / 'src' + '"'] +
             exhaustive_switch_args,
  install : false)
test('unit', urnetwork_tests, protocol : 'exitcode', timeout : 300)
# by itself, so that a machine without a language that writes "2,8" shows a skip here
# and not a pass above
test('unit-decimal-comma', urnetwork_tests, args : ['DecimalComma'], protocol : 'exitcode',
     timeout : 300)

# The location override's real state machine, whose daemon calls run off the
# main loop, against a writer whose calls hold until the test answers them. It
# needs glib, which the unit binary above leaves out, so it is a binary of its
# own; ControlClient.cpp only for the daemon writer's transport, as the daemon.
location_override_tests = executable('location-override-tests',
  sources : [
    'tests/main.cpp',
    'tests/LocationOverrideLaunchTest.cpp',
    'src/LocationOverride.cpp',
    'src/LocationOverrideState.cpp',
    'src/ConnectCommandQueue.cpp',
    'src/ControlClient.cpp',
  ],
  include_directories : include_directories('src', 'tests'),
  dependencies : [gio, json, threads],
  cpp_args : exhaustive_switch_args,
  install : false)
test('location-override', location_override_tests, protocol : 'exitcode',
     timeout : 300)

# What a click on one of the sidecar's notifications opens; glib keeps it out of the
# unit binary.
sidecar_notice_target_tests = executable('sidecar-notice-target-tests',
  sources : ['tests/main.cpp', 'tests/SidecarNoticeTargetTest.cpp'],
  include_directories : include_directories('src', 'tests'),
  dependencies : [gio],
  cpp_args : exhaustive_switch_args,
  install : false)
test('sidecar-notice-target', sidecar_notice_target_tests, protocol : 'exitcode')

# The file that another program gets; it needs glib, too.
sidecar_handed_file_tests = executable('sidecar-handed-file-tests',
  sources : ['tests/main.cpp', 'tests/SidecarHandedFileTest.cpp', 'src/sidecar/HandedFile.cpp'],
  include_directories : include_directories('src', 'tests'),
  dependencies : [gio],
  cpp_args : exhaustive_switch_args,
  install : false)
test('sidecar-handed-file', sidecar_handed_file_tests, protocol : 'exitcode')

# The tray's menu as a desktop's tray host reads it: the real src/Tray.cpp over
# D-Bus, with the bus in the test. It needs gio, which the unit binary above
# leaves out, so it is a binary of its own.
tray_menu_bus_tests = executable('tray-menu-bus-tests',
  sources : [
    'tests/main.cpp',
    'tests/TrayMenuBusTest.cpp',
    'src/Tray.cpp',
  ],
  include_directories : include_directories('src', 'tests'),
  dependencies : [gio, json, threads],
  cpp_args : exhaustive_switch_args,
  install : false)
test('tray-menu-bus', tray_menu_bus_tests, protocol : 'exitcode',
     timeout : 300)

# The device clock message's duration in full words (src/DurationWords.cpp)
# against ICU itself, in the languages the catalogs carry. It needs ICU, which
# the unit binary above leaves out, so it is a binary of its own, built
# wherever ICU is found.
icu_for_tests = dependency('icu-i18n', required : false)
icu_uc_for_tests = dependency('icu-uc', required : false)
if icu_for_tests.found() and icu_uc_for_tests.found()
  duration_words_tests = executable('duration-words-tests',
    sources : [
      'tests/main.cpp',
      'tests/DurationWordsTest.cpp',
      'src/DurationWords.cpp',
    ],
    include_directories : include_directories('src', 'tests'),
    dependencies : [icu_for_tests, icu_uc_for_tests],
    cpp_args : ['-DUR_HAVE_ICU'] + exhaustive_switch_args,
    install : false)
  test('duration-words', duration_words_tests, protocol : 'exitcode', timeout : 300)
endif

# The words of the service's banner and dialog, by the ids of the sdk's snapshot; the
# sdk's header keeps it out of the unit binary.
service_words_tests = executable('service-words-tests',
  sources : ['tests/main.cpp', 'tests/ServiceWordsTest.cpp'],
  include_directories : [include_directories('src', 'tests'), sdk_inc],
  dependencies : [sdk_lib],
  cpp_args : sdk_warn_args + exhaustive_switch_args,
  build_rpath : sdk_root,
  install : false)
test('service-words', service_words_tests, protocol : 'exitcode')

# The words of what may be lost for good, by the sdk's ids; the same header, and glib's
# lookup of the words.
sidecar_inbox_loss_tests = executable('sidecar-inbox-loss-tests',
  sources : [
    'tests/main.cpp',
    'tests/SidecarInboxLossTest.cpp',
    'src/sidecar/account/InboxLossWords.cpp',
  ],
  include_directories : [include_directories('src', 'tests'), sdk_inc],
  dependencies : [gio, sdk_lib],
  cpp_args : ['-DUR_SRC_DIR="' + meson.project_source_root() / 'src' + '"'] + i18n_args +
             sdk_warn_args + exhaustive_switch_args,
  build_rpath : sdk_root,
  install : false)
test('sidecar-inbox-loss', sidecar_inbox_loss_tests, protocol : 'exitcode')

# The title bar's close button over hides to the tray (src/WindowApplication.hpp),
# on GTK itself. GTK needs a display: Xvfb's where xvfb-run is installed, else
# the session's, and with neither the test says that it is skipped.
if build_gui
  window_application_tests = executable('window-application-tests',
    sources : ['tests/WindowApplicationTest.cpp'],
    include_directories : include_directories('src', 'tests'),
    dependencies : [gtkmm],
    install : false)
  xvfb_run = find_program('xvfb-run', required : false)
  if xvfb_run.found()
    test('window-application', xvfb_run, args : ['-a', window_application_tests],
         env : ['GDK_BACKEND=x11', 'GSK_RENDERER=cairo'], protocol : 'exitcode',
         timeout : 300)
  else
    test('window-application', window_application_tests, protocol : 'exitcode',
         timeout : 300)
  endif
endif

# Execute the real auth/logout methods with controllable SDK, storage and GTK
# boundaries; mutation controls prove the tests reject the original races.
auth_session_python = find_program('python3')
auth_session_regression = meson.current_source_dir() / 'tests/AuthSessionRegression.py'
test('auth-session', auth_session_python, args : [auth_session_regression],
     timeout : 300)
test('auth-session-retired-epoch-control', auth_session_python,
     args : [auth_session_regression, '--negative-control', 'epoch'], timeout : 300)
test('auth-session-async-logout-control', auth_session_python,
     args : [auth_session_regression, '--negative-control', 'async-logout'],
     timeout : 300)
test('auth-session-unread-sign-in-control', auth_session_python,
     args : [auth_session_regression, '--negative-control', 'unread-sign-in'],
     timeout : 300)
test('auth-session-unnoted-sign-in-control', auth_session_python,
     args : [auth_session_regression, '--negative-control', 'unnoted-sign-in'],
     timeout : 300)

# Execute the main loop's reads of the stored sign-in (ParseByJwt, StoredByJwt)
# and its publication off the main loop with a write holding the sdk's auth
# lock; the controls read on the main loop as before, publish a read that is
# not the newest, or one made while a sign-out holds the value, and are caught.
stored_sign_in_regression = meson.current_source_dir() / 'tests/StoredSignInRegression.py'
test('stored-sign-in', auth_session_python, args : [stored_sign_in_regression],
     timeout : 300)
test('stored-sign-in-inline-read-control', auth_session_python,
     args : [stored_sign_in_regression, '--negative-control', 'inline-read'],
     timeout : 300)
test('stored-sign-in-no-revision-control', auth_session_python,
     args : [stored_sign_in_regression, '--negative-control', 'no-revision'],
     timeout : 300)
test('stored-sign-in-no-hold-control', auth_session_python,
     args : [stored_sign_in_regression, '--negative-control', 'no-hold'],
     timeout : 300)

# Execute the low-data warning's real decisions with a write holding the sdk's
# auth lock: the balance store's ask answers, and the decisions come in the
# order asked; the controls decide on the caller's thread, or ask the end
# before the warning, and are caught.
low_data_warning_regression = meson.current_source_dir() / 'tests/LowDataWarningRegression.py'
test('low-data-warning', auth_session_python, args : [low_data_warning_regression],
     timeout : 300)
test('low-data-warning-inline-control', auth_session_python,
     args : [low_data_warning_regression, '--negative-control', 'inline'],
     timeout : 300)
test('low-data-warning-ended-first-control', auth_session_python,
     args : [low_data_warning_regression, '--negative-control', 'ended-first'],
     timeout : 300)

# Execute the setters the window calls on the main loop with a command holding
# mutex_: each answers, the main loop reads what it wrote, and the writes reach
# the device and the local state in the order made; the control takes mutex_
# again in each setter and is caught.
setter_regression = meson.current_source_dir() / 'tests/SetterRegression.py'
test('setters', auth_session_python, args : [setter_regression], timeout : 300)
test('setters-mutex-control', auth_session_python,
     args : [setter_regression, '--negative-control', 'mutex'], timeout : 300)

# Execute the provider-locations sheet's real SdkHost calls with a command
# holding mutex_ and the daemon holding a removal's answer; the controls take
# mutex_ again, or make the removal's rpc on the main loop, and must be caught.
provider_sheet_regression = meson.current_source_dir() / 'tests/ProviderSheetRegression.py'
test('provider-sheet', auth_session_python, args : [provider_sheet_regression],
     timeout : 300)
test('provider-sheet-mutex-control', auth_session_python,
     args : [provider_sheet_regression, '--negative-control', 'mutex'], timeout : 300)
test('provider-sheet-inline-remove-control', auth_session_python,
     args : [provider_sheet_regression, '--negative-control', 'inline-remove'],
     timeout : 300)

# Run the real Blocked locations sheet, both of its doors (the Settings row and
# the Network page's detail row) and the window's sheet guard and auth handler on
# GTK 4 widgets, with the SDK's four calls scripted. Each control removes one
# guard and must be caught. GUI builds only; a runner with no display skips them
# (exit 77).
if build_gui
  blocked_locations_sheet_args = [meson.current_source_dir() /
                                  'tests/BlockedLocationsSheetRegression.py',
                                  '--sdk-include', sdk_root]
  foreach flag : sdk_warn_args
    blocked_locations_sheet_args += ['--cxxflag=' + flag]
  endforeach
  blocked_locations_sheet_env = ['CXX=' + ' '.join(cpp.cmd_array())]
  test('blocked-locations-sheet', auth_session_python, args : blocked_locations_sheet_args,
       env : blocked_locations_sheet_env, timeout : 300)
  foreach control : ['stale-reply', 'auth-turnover', 'window-guard']
    test('blocked-locations-sheet-' + control + '-control', auth_session_python,
         args : blocked_locations_sheet_args + ['--negative-control', control],
         env : blocked_locations_sheet_env, timeout : 300)
  endforeach
endif

# A section's list and its page as GTK lays them out (src/sidecar/ListBesidePage.cpp),
# with the widths today's Account page asks for in three languages. GUI builds only; a
# runner with no display skips it (exit 77).
if build_gui
  sidecar_list_beside_page = executable('sidecar-list-beside-page-tests',
    sources : [
      'tests/SidecarListBesidePageTest.cpp',
      'src/sidecar/ListBesidePage.cpp',
    ],
    include_directories : include_directories('src', 'tests'),
    dependencies : [gtkmm, adwaita],
    install : false)
  test('sidecar-list-beside-page', sidecar_list_beside_page, protocol : 'exitcode', timeout : 120)
endif

# Drive the real tray (src/Tray.cpp) over D-Bus the way a desktop's tray host
# does: its StatusNotifierItem registers with a watcher, and its network menu
# opens, lists the devices in order, copies a shown row and closes, on a bus the
# fixture holds (no session bus, no display, no GTK). Each control removes one
# guard and must be caught. A runner without gio-2.0 or nlohmann_json skips them
# (exit 77). With --session-bus the fixture takes DBUS_SESSION_BUS_ADDRESS
# instead (dbus-run-session on Linux).
tray_menu_sni_smoke_args = [meson.current_source_dir() / 'tests/TrayMenuSniSmoke.py']
tray_menu_sni_smoke_env = ['CXX=' + ' '.join(cpp.cmd_array())]
test('tray-menu-sni-smoke', auth_session_python, args : tray_menu_sni_smoke_args,
     env : tray_menu_sni_smoke_env, timeout : 300)
foreach control : ['sender-guard', 'shown-guard', 'submenu-close', 'offline-header',
                   'stale-session', 'closed-read', 'stale-thread']
  test('tray-menu-sni-smoke-' + control + '-control', auth_session_python,
       args : tray_menu_sni_smoke_args + ['--negative-control', control],
       env : tray_menu_sni_smoke_env, timeout : 300)
endforeach

# Run the Connect page's contract and session rows through a minute of pushes
# over fake widgets: no push builds a row again, and a selected id stays so.
connect_rows_regression = meson.current_source_dir() / 'tests/ConnectRowsRegression.py'
test('connect-rows', auth_session_python, args : [connect_rows_regression],
     timeout : 300)

# Show and hide a page of loading bars over fake widgets: they move only while
# they are on screen.
skeleton_shimmer_regression = meson.current_source_dir() / 'tests/SkeletonShimmerRegression.py'
test('skeleton-shimmer', auth_session_python, args : [skeleton_shimmer_regression],
     timeout : 300)

test('appimage-gsettings-schema-closure',
     find_program('../packaging/gsettings.test.sh'),
     protocol : 'exitcode', timeout : 300)

# make-flatpak.sh installs the runtime and SDK the manifest names, whatever
# RUNTIME_VERSION the pipeline passes, and gives the build ur-engine and go-apps
# with a module that keeps them as they are. Fake flatpak and flatpak-builder,
# no network.
test('flatpak-runtime',
     find_program('../packaging/flatpak-runtime.test.sh'),
     protocol : 'exitcode', timeout : 300)

# install.sh --update checks the stable release source, digest and signature
# before running the downloaded installer. The offline fixture uses real
# OpenSSL and takes around 30 seconds on the emulated amd64 daemon builder.
test('tarball-update-release-source',
     find_program('../packaging/tarball-update.test.sh'),
     protocol : 'exitcode',
     timeout : 300)

# install.sh's apt channel on Debian/Ubuntu: apt.ur.io is added only with the
# signing key install.sh pins by fingerprint; a keyring holding any other key
# (fetched, or already in /etc/apt/keyrings) is refused before apt uses it, and
# the tarball install runs instead. Fake curl, apt-get and dpkg; no network,
# and nothing outside a scratch directory is written. About 5 seconds natively;
# the timeout leaves room for the emulated amd64 daemon builder.
test('tarball-apt-channel',
     find_program('../packaging/tarball-apt.test.sh'),
     protocol : 'exitcode',
     timeout : 300)

# urnetwork-exclude: the command runs in the user's urnetwork-exclude.slice,
# created and let out by urnetworkd before the command starts, and a host
# without the cgroup v2 unified hierarchy is refused. Fake systemd-run/sleep,
# nothing on the host touched.
test('exclude-launcher',
     find_program('../packaging/urnetwork-exclude.test.sh'),
     protocol : 'exitcode', timeout : 300)

# No package carries ur. The daemon packages carry the unlock helper, and
# install.sh and uninstall.sh place and remove it in both layouts; the AppImage
# and the Flatpak get ur-engine and go-apps as they were given. A build without
# them is refused where the release requires them. Synthetic staging tree,
# --prefix installs, nothing on the host touched.
test('packaging-app-helpers',
     find_program('../packaging/app-helpers.test.sh'),
     protocol : 'exitcode')

# /usr/bin/urnetwork: the autostart entry's --autostart reaches the GUI as
# URNETWORK_AUTOSTART=1, never as an option a GUI from before it refuses. Fake
# GUI and flatpak, emptied environment, nothing on the host touched.
test('launcher-autostart',
     find_program('../packaging/urnetwork-launcher.test.sh'),
     protocol : 'exitcode', timeout : 300)

# The tun's address carries no prefix route into main, the table the daemon's
# own marked sockets use (TunnelPolicy.hpp, TunAddressArgv), measured on the
# real kernel in a throwaway network namespace. Needs root and a tun device;
# skips (exit 77) without them, and touches nothing outside the namespace.
test('tun-prefix-route-netns',
     find_program('tests/tun-prefix-route-netns.sh'),
     protocol : 'exitcode', timeout : 300)

# ABI floor gate (APPIMAGE.md R9/§10c): the daemon and the vendored SDK must
# reference no glibc symbol newer than the floor the packaging declares. The
# declaration is hand-written (nfpm does not run dpkg-shlibdeps), so this test
# is the only thing coupling it to the actual binary. Skips (exit 77) on a
# non-Linux dev tree.
test('glibc-floor',
     find_program('tests/glibc-floor-gate.sh'),
     args : [get_option('glibc_floor'),
             meson.current_build_dir() / 'urnetworkd',
             meson.project_source_root() / 'third_party' / 'urnetwork-sdk' / sdk_arch /
               'libURnetworkSdk.so'],
     protocol : 'exitcode', timeout : 300)

# builds + installs the message catalogs (and the maintainer pot/update-po
# targets). Must live in po/: i18n.gettext() reads POTFILES.in and LINGUAS from
# the calling subdir.
subdir('po')
