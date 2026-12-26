// SPDX-License-Identifier: MPL-2.0
#include "TeamSignInHost.hpp"

#include <unistd.h>

#include <nlohmann/json.hpp>

#include "AppPrefs.hpp"
#include "I18n.hpp"

namespace urnw::team_sign_in {
namespace {

static_assert(kOffered == urnet::TeamLoginOffered && kOpening == urnet::TeamLoginOpening &&
              kBrowser == urnet::TeamLoginBrowser && kFinishing == urnet::TeamLoginFinishing &&
              kLink == urnet::TeamLoginLink && kLinking == urnet::TeamLoginLinking &&
              kPending == urnet::TeamLoginPending && kDone == urnet::TeamLoginDone &&
              kFailed == urnet::TeamLoginFailed && kRequired == urnet::TeamSsoRequiredErrorCode);

class SdkCalls : public Calls {
 public:
  explicit SdkCalls(urnet::TeamLoginViewController controller)
      : controller_(std::move(controller)) {}
  ~SdkCalls() override {
    subscription_.reset();
    controller_.stop();
    controller_.close();
  }

  Shown Read() const override {
    const std::optional<urnet::TeamLoginSnapshot> now = controller_.getSnapshot();
    if (!now) return {};
    return {now->state_id, now->url, now->open_id, now->network_name, now->error_id};
  }
  void Listen(std::function<void()> changed) override {
    subscription_ = std::make_unique<urnet::Sub>(controller_.addListener(std::move(changed)));
    controller_.start();
  }
  void Look(const std::string& email) override { controller_.look(email); }
  void Open() override { controller_.open(); }
  void Return(const std::string& url) override { controller_.return_(url); }
  void Cancel() override { controller_.cancel(); }
  void Link(const std::string& byJwt) override { controller_.link(byJwt); }
  std::string TakeByJwt() override { return controller_.takeByJwt(); }
  std::string Encode() const override { return controller_.encode(); }
  void Restore(const std::string& encoded) override { controller_.restore(encoded); }

 private:
  urnet::TeamLoginViewController controller_;
  std::unique_ptr<urnet::Sub> subscription_;
};

class FileStore : public Store {
 public:
  explicit FileStore(std::string path) : path_(std::move(path)) {}

  std::optional<Kept> Load() const override {
    const nlohmann::json all = prefs::ReadAllAt(path_);
    Kept kept{prefs::ValueOr(all, "server", std::string()),
              prefs::ValueOr(all, "encoded", std::string()),
              prefs::ValueOr(all, "saved_at_ms", int64_t{0})};
    if (kept.encoded.empty()) return std::nullopt;
    return kept;
  }
  void Save(const Kept& kept) override {
    const nlohmann::json all = {
        {"server", kept.server}, {"encoded", kept.encoded}, {"saved_at_ms", kept.savedAtMillis}};
    // a sign-in that can't be kept still goes on in this process
    if (prefs::ReplaceFile(path_, all.dump()) != 0) g_warning("the Team's sign-in wasn't kept");
  }
  void Clear() override { ::unlink(path_.c_str()); }

 private:
  const std::string path_;
};

}  // namespace

std::unique_ptr<Calls> OpenCalls(const urnet::Api& api) {
  urnet::TeamLoginViewController controller =
      api.openTeamLoginViewController(urnet::OAuthPlatformLinux);
  if (!controller) return nullptr;
  return std::make_unique<SdkCalls>(std::move(controller));
}

std::unique_ptr<Store> MakeStore() {
  std::string path = prefs::PrefsPath();
  path = path.substr(0, path.rfind('/')) + "/team_sign_in.json";
  return std::make_unique<FileStore>(std::move(path));
}

std::string RequiredText() {
  return T_("team_sso_required",
            "Your Team signs in through its own provider. Enter your work email, then choose "
            "“Continue with your Team’s sign-in”.");
}

std::string ErrorWords(const std::string& errorId) {
  const std::optional<Text> text = ErrorText(errorId);
  return text ? std::string(g_dpgettext2(GETTEXT_PACKAGE, text->key, text->english))
              : std::string();
}

}  // namespace urnw::team_sign_in
