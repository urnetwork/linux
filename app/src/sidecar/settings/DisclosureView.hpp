// One disclosure whole, in the policy's own words and order: what it is about, what
// could be exposed, what stays private, and last which edition of it this is
// (sdk sidecar_disclosure_text.go). Never shortened.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <vector>

#include "sidecar/Page.hpp"

namespace urnw::sidecar {

// What a notice is about, which is its title: never its first sentence, nor its
// provider's label ("No TEE"). By the family of its id ("search:parallel"), and "" for
// one that this version doesn't know.
std::string DisclosureSubject(const std::string& id);
// Whether nothing names it but its own sentence. That is its title then, whole, and
// doesn't stand under it again. Its id names nothing to a person.
inline bool GoesBySentence(const std::string& id, const std::string& label) {
  return label.empty() && DisclosureSubject(id).empty();
}
// The subject, and for an unknown one its label, or the sentence.
std::string DisclosureTitle(const std::string& id, const std::string& label,
                            const std::string& sentence = {});

class DisclosureView : public Column {
 public:
  DisclosureView();
  // `Text` is the sdk's SidecarDisclosureText. `titled`: its sentence is the title over it.
  template <typename Text>
  void Show(const Text& text, bool titled = false) {
    Set({text.version, text.id, text.text_version, text.text_revision, text.locale, text.summary,
         text.label_text, text.asks_text, ValuesOf(text.exposed), ValuesOf(text.private_), titled});
  }
  // All that it says now, for what accepts it (Screen::SetFootRequest).
  std::string Words() const;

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
    bool titled = false;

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
  text.id = "search:parallel";
  text.text_version = 3;
  text.text_revision = 1;
  text.locale = "en";
  text.label_text = "Parallel";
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
