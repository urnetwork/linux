sidecar_sources += files(
  'AllowedDomains.cpp',
  'BlockedScreen.cpp',
  'BrowsersScreen.cpp',
  'BurnerArea.cpp',
  'BurnerParts.cpp',
  'CategoryScreen.cpp',
  'CleanupScreen.cpp',
  'ComposeScreen.cpp',
  'ComposeWords.cpp',
  'EditInboxSheet.cpp',
  'GroupScreen.cpp',
  'HomeScreen.cpp',
  'IndexerNotice.cpp',
  'IndexerScreen.cpp',
  'LoginEnd.cpp',
  'MailFileSheet.cpp',
  'MailListScreen.cpp',
  'MailRow.cpp',
  'MailToolsScreen.cpp',
  'MessageScreen.cpp',
  'NewCategoryScreen.cpp',
  'NewGroupScreen.cpp',
  'OutboxScreen.cpp',
  'PeoplePicker.cpp',
  'RecordsScreen.cpp',
  'RulesScreen.cpp',
  'SearchScreen.cpp',
  'SentBody.cpp',
  'SpamScreen.cpp',
)
if developer_shell
  sidecar_sources += files('BurnerPreviews.cpp', 'PagePreviews.cpp')
endif
# tests/, one line each: GTK-free, in the unit binary
sidecar_test_sources += files(
  '../../../tests/SidecarBrowsersTest.cpp',
  '../../../tests/SidecarBurnerTest.cpp',
  '../../../tests/SidecarMailIndexerTest.cpp',
  '../../../tests/SidecarMailSpamTest.cpp',
)
