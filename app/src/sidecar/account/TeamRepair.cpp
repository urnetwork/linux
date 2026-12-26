// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamRepair.hpp"

#include "I18n.hpp"
#include "UrTheme.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {
namespace {

// Why the repair is over or can't do an act; "" for anything else.
std::string RepairWords(const std::string& id) {
  if (id == urnet::TeamRepairErrorExpired)
    return T_("team_repair_expired", "This page has ended. Sign in again to open a new one.");
  if (id == urnet::TeamRepairErrorUsed) return T_("team_repair_used", "You did this already.");
  if (id == urnet::TeamRepairErrorOtherOwner)
    return T_("team_repair_other_owner",
              "Another Owner can still sign in. Only they can remove the provider or allow other "
              "ways to sign in.");
  if (id == urnet::TeamRepairErrorRefused)
    return T_("team_repair_refused", "You can’t repair this Team’s sign-in.");
  return {};
}

}  // namespace

TeamRepairWindow::TeamRepairWindow(Gtk::Window& over, const Loops& loops, Controller controller,
                                   std::function<void()> closed)
    : closed_(std::move(closed)),
      holder_(loops, [this](const auto& snapshot) { Draw(snapshot.get()); }),
      change_(*this,
              {[this](int64_t id, const std::string& secret) {
                 holder_.Act([id, secret](const Controller& c) { c.setNewSecret(id, secret); });
               },
               [this](int64_t id) {
                 holder_.Act([id](const Controller& c) { c.confirmChange(id); });
               },
               [this](int64_t id) {
                 holder_.Act([id](const Controller& c) { c.closeChange(id); });
               }},
              RepairWords) {
  Build(over);
  // it is taken: there is no other of this repair
  holder_.Open([held = std::make_shared<Controller>(std::move(controller))] {
    return std::move(*held);
  });
}

#ifdef UR_DEVELOPER_SHELL
TeamRepairWindow::TeamRepairWindow(Gtk::Window& over, const Loops& loops, const Snapshot& sample)
    : holder_(loops, {}), change_(*this, {[](int64_t, const std::string&) {}, [](int64_t) {},
                                          [](int64_t) {}}, RepairWords) {
  Build(over);
  Draw(&sample);
}
#endif

TeamRepairWindow::~TeamRepairWindow() { holder_.Close(); }

void TeamRepairWindow::Build(Gtk::Window& over) {
  EnsureBrandCss();
  EnsureKitCss();
  set_transient_for(over);
  set_modal(true);
  set_default_size(560, 640);
  set_hide_on_close(true);
  add_css_class("ur-sc");
  signal_close_request().connect(
      [this] {
        holder_.Close();
        if (closed_) closed_();
        return false;
      },
      false);
  auto keys = Gtk::EventControllerKey::create();
  keys->signal_key_pressed().connect(
      [this](guint key, guint, Gdk::ModifierType) {
        if (key != GDK_KEY_Escape) return false;
        close();
        return true;
      },
      false);
  add_controller(keys);

  why_ = column_.AddNote({});
  column_.AddCard(next_);
  acts_ = {
      [this](const std::string& id) {
        holder_.Act([id](const Controller& c) { c.openRenew(id); });
      },
      [this](const std::string& id) {
        holder_.Act([id](const Controller& c) { c.openRemove(id); });
      }};
  column_.AddCard(providers_);
  column_.AddCard(require_);
  column_.AddCard(refused_);
  auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  again_ = MakeButton(ButtonKind::Secondary, {T_("try_again", "Try again"), [this] {
                        holder_.Act([](const Controller& c) { c.refresh(); });
                      }});
  signIn_ = MakeButton(ButtonKind::Primary, {T_("sign_in", "Sign in"), [this] { close(); }});
  foot->append(*again_);
  foot->append(*signIn_);
  column_.AddBlock(*foot);
  column_.set_margin(16);

  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_child(column_);
  set_child(*scroller);
  Draw(nullptr);
}

void TeamRepairWindow::Draw(const Snapshot* snapshot) {
  const std::string state = snapshot ? snapshot->state_id : std::string();
  const bool over = state == urnet::TeamRepairEnded;
  const bool ready = state == urnet::TeamRepairReady;
  const bool failed = state == urnet::TeamRepairFailed;
  const std::string team = snapshot ? Outside(snapshot->network_name) : std::string();
  set_title(snapshot ? Format(T_("team_repair_title", "Repair the sign-in of {}"), team)
                     : std::string());
  std::string why;
  if (over) {
    why = RepairWords(snapshot->error_id);
    if (why.empty()) why = RepairWords(urnet::TeamRepairErrorExpired);
  } else if (snapshot) {
    why = Format(T_("team_repair_why",
                    "{} takes only its provider’s sign-in, so yours didn’t work. As an Owner you "
                    "can repair the provider here. The rest of the Team opens once you’re signed "
                    "in."),
                 InSentence(team));
  }
  why_->set_text(why);
  why_->set_visible(!why.empty());
  const std::string nextId = snapshot ? snapshot->next_id : std::string();
  const std::string next =
      nextId == urnet::TeamRepairNextOwn ? T_("team_repair_next_own", "Now sign in your own way.")
      : nextId == urnet::TeamRepairNextTeam
          ? T_("team_repair_next_team", "Now sign in through your Team again.")
          : "";
  next_.Show(over ? std::string() : next);

  std::vector<urnet::SidecarTeamProviderRow> providers;
  if (ready && snapshot->providers) providers = *snapshot->providers;
  ShowProviders(providers_, providers, ready && snapshot->required,
                {ready && snapshot->can_renew, ready && snapshot->can_remove}, acts_);
  require_.Show(ready && snapshot->can_not_require ? std::vector<std::string>{"require"}
                                                   : std::vector<std::string>{},
                [&](Row& row, size_t) {
                  row.SetTitle(T_("team_provider_require", "Require this sign-in"));
                  row.SetSwitch(snapshot->required, [this](bool on) {
                    if (!on) holder_.Act([](const Controller& c) { c.openNotRequire(); });
                  });
                });
  std::string refused = ready ? RepairWords(snapshot->reason_id) : std::string();
  if (failed) {
    refused = RepairWords(snapshot->error_id);
    if (refused.empty()) refused = T_("something_went_wrong", "Something went wrong.");
  }
  refused_.Show(refused);
  again_->set_visible(failed);
  signIn_->set_visible(over || !next.empty());
  change_.Show(snapshot && !over ? snapshot->change : std::nullopt);
}

}  // namespace urnw::sidecar::account
