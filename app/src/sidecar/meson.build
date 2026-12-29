# The sidecar's screens: the parts every area is made of, then a directory for each
# area. An area adds its sources and tests in its own meson.build.
sidecar_sources = files(
  'AccountList.cpp',
  'Areas.cpp',
  'CodeText.cpp',
  'ComputeBar.cpp',
  'ClockWatch.cpp',
  'ComputeBarFeed.cpp',
  'HandedFile.cpp',
  'Host.cpp',
  'Kit.cpp',
  'KitControls.cpp',
  'LimitWords.cpp',
  'ListBesidePage.cpp',
  'MoreBelow.cpp',
  'Notices.cpp',
  'OnlyDevice.cpp',
  'Page.cpp',
  'Screen.cpp',
  'ScreenWindow.cpp',
  'SectionIcon.cpp',
  'SectionTabs.cpp',
  'ShellFrame.cpp',
  'Unlock.cpp',
  'WindowedList.cpp',
)
sidecar_test_sources = files(
  '../../tests/ComputeBarPlacesTest.cpp',
  '../../tests/ComputeBarViewTest.cpp',
  '../../tests/ComputePaygoTest.cpp',
  '../../tests/ComputeRefundTest.cpp',
  '../../tests/SidecarCodeBreaksTest.cpp',
  '../../tests/SidecarHostTest.cpp',
  '../../tests/SidecarHandedFileTest.cpp',
  '../../tests/SidecarSectionMotionTest.cpp',
  '../../tests/SidecarSeenToEndTest.cpp',
)
if developer_shell
  sidecar_sources += files('Previews.cpp')
endif
subdir('burner')
subdir('bot')
subdir('support')
subdir('account')
subdir('storage')
subdir('settings')
