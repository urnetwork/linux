// With post-quantum encryption on, the default since 2026-11-24, the location
// list holds only the locations with post-quantum supply, on every app. The
// rule lives in the sdk's LocationsViewController (sdk
// locations_api_post_quantum_test.go). A session's list is that controller on
// the device; the Network page's list with no session was a port of its fetch
// onto the in-process Api, without the filter, so it listed every location,
// the ones a post-quantum connect can never use included (owner 2026-12-08:
// "Fix now, through the SDK"). It is now the same controller, opened on the
// Api and told the stored profile's post-quantum setting. The page needs GTK
// and the SDK, so this reads its source.
// SPDX-License-Identifier: MPL-2.0
#include <fstream>
#include <sstream>
#include <string>

#include "TestHarness.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadPostQuantumListSource(const std::string& name) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + name, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// From `signature` to the closing brace in column 0; empty when it is gone.
std::string PostQuantumListBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool PostQuantumListBefore(const std::string& text, const std::string& first,
                           const std::string& second) {
  const size_t a = text.find(first);
  const size_t b = text.find(second);
  return a != std::string::npos && b != std::string::npos && a < b;
}

}  // namespace

// The stored profile's setting, told before the first request; each arming
// tells it again, so a change made on the Connect page asks again.
UR_TEST(LocationsPostQuantumWiring_TheNoDeviceListIsTheSdkControllerOnTheApi) {
  const std::string page = ReadPostQuantumListSource("NetworkPage.cpp");
  UR_EXPECT_TRUE(!page.empty());
  const std::string ensure = PostQuantumListBody(page, "void NetworkPage::EnsureApiLocations() {");
  UR_EXPECT_TRUE(PostQuantumListBefore(ensure, "host_.GetPerformanceProfile()",
                                       "profile->post_quantum_encryption"));
  UR_EXPECT_TRUE(PostQuantumListBefore(ensure, "apiLocationsVc_ = host_.api().openLocationsViewController();",
                                       "apiLocationsVc_->setPostQuantumEncryption(postQuantum);"));
  UR_EXPECT_TRUE(PostQuantumListBefore(ensure, "apiLocationsVc_->setPostQuantumEncryption(postQuantum);",
                                       "apiLocationsVc_->setQuery(query_);"));
  // a controller of an Api the host replaced is closed first
  UR_EXPECT_TRUE(PostQuantumListBefore(
      ensure, "if (apiLocationsVc_ && apiLocationsApiHandle_ != host_.api().handle()) CloseApiLocations();",
      "apiLocationsVc_ = host_.api().openLocationsViewController();"));
}

// The port of the controller's fetch and buckets is gone.
UR_TEST(LocationsPostQuantumWiring_TheNetworkPageFetchesNothingItself) {
  const std::string page = ReadPostQuantumListSource("NetworkPage.cpp");
  UR_EXPECT_TRUE(!page.empty());
  UR_EXPECT_TRUE(page.find("getFilteredLocationsFromResult(") == std::string::npos);
  UR_EXPECT_TRUE(page.find("api().getProviderLocations(") == std::string::npos);
  UR_EXPECT_TRUE(page.find("api().findProviderLocations(") == std::string::npos);
}
