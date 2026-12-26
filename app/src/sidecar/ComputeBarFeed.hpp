// The one controller behind every compute balance bar of the app (ComputeBar.hpp), beside
// the one of the transfer balance. It is the account's own, so it is open while somebody
// is signed in, with or without a sidecar set up, and follows while the window shows. The
// compute balance is a part of the beta (decision 1429): it is on only while the sidecar's
// shell is open. Off, nothing is read and no bar is drawn. The sdk reads it again with each
// read of the transfer balance, and after a charge of the sidecar that is attached: there
// is no timer here.
//
// GTK main loop only; the window owns it, and lets it go before the Host.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <sigc++/sigc++.h>

#include "sidecar/ComputeBar.hpp"

namespace urnw::sidecar {

class Host;

class ComputeBarFeed {
 public:
  ComputeBarFeed(Host& host, ComputeBarSource& source);
  ~ComputeBarFeed();

  ComputeBarFeed(const ComputeBarFeed&) = delete;
  ComputeBarFeed& operator=(const ComputeBarFeed&) = delete;

  // Looks who is signed in now (Host::signIn), and whether the shell is open for them:
  // another one's amounts never stay.
  void Follow();
  void SetShown(bool shown);
  void Refresh();

#ifdef UR_DEVELOPER_SHELL
  // Values written in a preview, in the controller's place: they show by the same rule.
  void ShowSample(ComputeBarView view);
#endif

 private:
  struct Bar;

  void Open();
  void Draw();
  void Give(bool mayBeAnothers);

  Host& host_;
  ComputeBarSource& source_;
  std::unique_ptr<Bar> bar_;
  std::optional<uint64_t> signIn_;
  bool on_ = false;
#ifdef UR_DEVELOPER_SHELL
  std::optional<ComputeBarView> sample_;
#endif
  std::vector<sigc::connection> connections_;
};

}  // namespace urnw::sidecar
