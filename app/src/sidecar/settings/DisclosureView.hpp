// One disclosure whole, in the policy's own words and order: what it is about, what
// could be exposed, what stays private, and last which edition of it this is
// (sdk sidecar_disclosure_text.go). Never shortened.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <vector>

#include "sidecar/Page.hpp"

namespace urnw::sidecar {

class DisclosureView : public Column {
 public:
  DisclosureView();
  // `Text` is the sdk's SidecarDisclosureText.
  template <typename Text>
  void Show(const Text& text) {
    Set({text.version, text.id, text.text_version, text.text_revision, text.locale, text.summary,
         text.label_text, text.asks_text, ValuesOf(text.exposed), ValuesOf(text.private_)});
  }

 private:
  struct Parts {
    int64_t version = 0;
    std::string id;
    int64_t textVersion = 0;
    int64_t textRevision = 0;
    std::string locale;
    std::string summary;
    std::string label;
    std::string asks;
    std::vector<std::string> exposed;
    std::vector<std::string> kept;

    bool operator==(const Parts& other) const;
  };
  void Set(Parts parts);

  Parts shown_;
};

#ifdef UR_DEVELOPER_SHELL
template <typename Text>
Text SampleDisclosure() {
  Text text;
  text.version = 1;
  text.id = "web-search";
  text.text_version = 3;
  text.text_revision = 1;
  text.locale = "en";
  text.label_text = "Web search";
  text.summary =
      "When an agent searches the web, the search provider sees the words it searches for.";
  text.exposed = std::vector<std::string>{
      "The words of each search, which can hold parts of what you are working on.",
      "The time of each search and the address it comes from."};
  text.private_ = std::vector<std::string>{"Your name, your network and your conversations."};
  text.asks = true;
  text.asks_text = "An agent searches only after you agree to this.";
  return text;
}
#endif

}  // namespace urnw::sidecar
