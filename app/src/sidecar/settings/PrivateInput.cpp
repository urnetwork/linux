// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/PrivateInput.hpp"

#include <string.h>

#include <optional>
#include <string>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/settings/Settings.hpp"

namespace urnw::sidecar::settings {
namespace {

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// The controller has no read by version: this gives it the shape that ControllerHolder
// reads.
class Controller {
 public:
  explicit Controller(urnet::SidecarHumanInputViewController controller)
      : controller_(std::move(controller)) {}
  explicit operator bool() const { return static_cast<bool>(controller_); }
  auto addListener(std::function<void()> heard) const {
    return controller_.addListener(std::move(heard));
  }
  struct Snapshot {
    int64_t version = 0;
    PrivateRequest now;
  };
  std::optional<Snapshot> getSnapshotSince(int64_t version) const {
    std::optional<PrivateRequest> now = controller_.getSnapshot();
    if (!now || now->version <= version) return std::nullopt;
    const int64_t read = now->version;
    return Snapshot{read, *std::move(now)};
  }
  void start() const { controller_.start(); }
  void stop() const { controller_.stop(); }
  void close() const { controller_.close(); }
  const urnet::SidecarHumanInputViewController& operator*() const { return controller_; }

 private:
  urnet::SidecarHumanInputViewController controller_;
};

// Why to read the address twice, "" for no reason.
std::string AddressWords(const std::string& flag) {
  if (flag.empty()) return {};
  if (flag == urnet::SidecarHumanInputAddressPlainHttp)
    return T_("private_address_http",
              "This address isn’t encrypted. What you type could be read on the way.");
  if (flag == urnet::SidecarHumanInputAddressPunycode)
    return T_("private_address_letters",
              "This address has letters that can pass for others. Check it letter by letter.");
  if (flag == urnet::SidecarHumanInputAddressLookalike)
    return T_("private_address_lookalike",
              "This address looks like a well-known name, but it’s spelled differently.");
  if (flag == urnet::SidecarHumanInputAddressIp)
    return T_("private_address_number",
              "This address is a number, not a name. Make sure you know where it goes.");
  return T_("private_address_unreadable",
            "This address can’t be read. Make sure you know where it goes.");
}

std::string ProtectionWords(const std::string& label) {
  if (label == "A2") return T_("bot_run_badge_tee_holder", "in a TEE, holder known");
  return bot::EvidenceWords(label);
}

// How an enclave reaches the internet. "" where this build has no words that are surely
// true.
std::string EgressWords(const std::string& egress) {
  if (egress == "none") return T_("private_egress_none", "no internet access");
  if (egress == "direct") return T_("private_egress_direct", "reaches the internet directly");
  if (egress == "auto" || egress == "exits")
    return T_("private_egress_network", "reaches the internet through URnetwork");
  return {};
}

std::string EndedWords(const std::string& why) {
  if (why == urnet::SidecarHumanInputNotConfirmed)
    return T_("private_ended_check",
              "The check on this device didn’t pass. Your agent can ask again.");
  if (why == urnet::SidecarHumanInputExpired)
    return T_("private_ended_late", "The request ran out of time. Your agent can ask again.");
  return T_("private_ended_run", "The run ended, or it changed what it asked for.");
}

// A sentence that stands out: the person looks twice before they type.
Gtk::Label* MakeWarning(const Glib::ustring& text) {
  auto* label = MakeParagraph(text);
  label->add_css_class("ur-sc-warned");
  return label;
}

std::string TitleOf(const PrivateRequest& request) {
  std::string asked;
  for (const auto& field : ValuesOf(request.fields)) {
    asked += (asked.empty() ? "" : ", ") + Shown(field.label);
  }
  if (request.agent.empty() || asked.empty())
    return T_("private_prompt", "Your agent requests private input");
  return Format(T_("private_prompt_agent", "Your agent {0} asks for: {1}"),
                InSentence(Shown(request.agent)), InSentence(asked));
}

}  // namespace

// ---- the request ---------------------------------------------------------------------------

PrivateInputSheet::PrivateInputSheet(Gtk::Widget& over, const PrivateRequest& request,
                                     Answers answers)
    : LiveSheet(over, TitleOf(request), {}), answers_(std::move(answers)) {
  // only its two buttons answer
  SetHeld(true);
  AddRequest(request);
  auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  foot->set_homogeneous(true);
  const auto add = [foot](ButtonKind kind, const Glib::ustring& label, std::function<void()> run) {
    auto* button = MakeButton(kind, {label, std::move(run)});
    button->set_hexpand(true);
    WrapButton(*button);
    foot->append(*button);
    return button;
  };
  auto* cancel = add(ButtonKind::Secondary, T_("cancel", "Cancel"), [this] {
    Clear();
    if (answers_.decline) answers_.decline();
  });
  if (!request.can_submit) {
    // no field that would look as if it could be answered here
    column().append(*MakeParagraph(T_(
        "private_cannot_answer", "This device can’t check that it’s you, so it can’t answer.")));
    SetFoot(*foot);
    set_focus(*cancel);
    return;
  }
  const auto& fields = ValuesOf(request.fields);
  slots_.resize(fields.size());
  for (size_t i = 0; i < fields.size(); ++i) AddField(fields[i], i);
  pending_ = MakeNote({});
  pending_->set_visible(false);
  column().append(*pending_);
  submit_ = add(ButtonKind::Primary, T_("private_submit", "Submit"), [this] { Submit(); });
  SetFoot(*foot);
  ShowSubmit();
  ShowPending(request.pending_count);
}

PrivateInputSheet::~PrivateInputSheet() { Clear(); }

// What a run read from outside comes first, and the call and the address are whole.
void PrivateInputSheet::AddRequest(const PrivateRequest& request) {
  const auto add = [this](Gtk::Widget& part, const std::string& text) {
    column().append(part);
    read_ += text + "\n";
  };
  if (request.unverified) {
    // the same request again: the check on this device was not passed
    const std::string again =
        T_("private_unverified", "Not confirmed. Nothing was sent. Try again.");
    add(*MakeWarning(again), again);
  }
  if (request.tainted) {
    const std::string outside =
        T_("private_outside", "This run read outside content. Check the destination.");
    add(*MakeWarning(outside), outside);
  }
  const std::string task = Shown(request.task);
  if (!task.empty()) {
    // the agent wrote it: under its name, so it never reads as a sentence of ours
    auto* lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
    auto* name = Gtk::make_managed<Gtk::Label>(T_("bot_agent_task", "Task"));
    name->add_css_class("ur-sc-detail");
    name->set_xalign(0);
    lines->append(*name);
    lines->append(*MakeParagraph(task));
    add(*lines, task);
  }
  const std::string call = Shown(request.call);
  add(*MakeCode(call), call);
  if (IsLongCall(request.call_char_count)) {
    const std::string length = Format(T_("private_call_length", "Characters: {}"),
                                      CountText(request.call_char_count));
    add(*MakeNote(length), length);
  }
  if (0 < request.hidden_count) {
    const std::string hidden =
        Format(TN_("programs_hidden_characters", "{} character you can’t see",
                   "{} characters you can’t see", static_cast<unsigned long>(request.hidden_count)),
               CountText(request.hidden_count));
    add(*MakeWarning(hidden), hidden);
  }
  if (!request.destination.empty()) {
    const std::string address = Shown(request.destination);
    auto* exact = MakeCode(address);
    exact->set_direction(Gtk::TextDirection::LTR);
    add(*exact, address);
  }
  const std::string flag =
      request.resembles.empty()
          ? AddressWords(request.destination_flag)
          : Format(T_("private_address_resembles", "This address looks like {}, but it isn’t."),
                   InSentence(Shown(request.resembles)));
  if (!flag.empty()) add(*MakeWarning(flag), flag);
  const std::string facts = JoinFacts(
      {Shown(request.provider), ProtectionWords(request.label), EgressWords(request.egress)});
  if (!facts.empty()) add(*MakeNote(facts), facts);
  if (request.in_enclave) {
    const std::string stays = T_("private_in_enclave",
                                 "What this command stores stays in the enclave, where your "
                                 "agents can use and read it.");
    add(*MakeWarning(stays), stays);
  }
  destination_ = Shown(request.destination);
}

void PrivateInputSheet::AddField(const urnet::SidecarHumanInputField& field, size_t index) {
  Slot& slot = slots_[index];
  slot.saved = field.saved;
  const std::string name = Shown(field.label);
  auto* lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  auto* label = Gtk::make_managed<Gtk::Label>(name);
  label->add_css_class("ur-sc-detail");
  label->set_xalign(0);
  label->set_wrap(true);
  lines->append(*label);
  if (field.saved) {
    lines->append(
        *MakeParagraph(T_("private_saved_check", "Use this saved secret for this run?")));
  } else {
    if (!field.saved_for.empty())
      lines->append(*MakeNote(
          Format(Shown(field.saved_for) == destination_
                     ? T_("private_saved_other_connection",
                          "Your saved {0} is for another connection to {1} and isn’t used here.")
                     : T_("private_saved_elsewhere",
                          "Your saved {0} is for {1} and isn’t used here."),
                 InSentence(name), InSentence(Shown(field.saved_for)))));
    auto* typed = Gtk::make_managed<Gtk::PasswordEntry>();
    typed->set_show_peek_icon(false);
    typed->add_css_class("ur-input");
    typed->add_css_class("ur-sc-input");
    kit::SetAccessibleLabel(*typed, name);
    // an input method learns nothing from it
    if (GtkEditable* inside = gtk_editable_get_delegate(GTK_EDITABLE(typed->gobj()));
        GTK_IS_TEXT(inside)) {
      gtk_text_set_input_hints(
          GTK_TEXT(inside),
          static_cast<GtkInputHints>(GTK_INPUT_HINT_PRIVATE | GTK_INPUT_HINT_NO_SPELLCHECK |
                                     GTK_INPUT_HINT_NO_EMOJI));
    }
    typed->property_text().signal_changed().connect([this] { ShowSubmit(); });
    slot.field = typed;
    lines->append(*typed);
  }
  column().append(*lines);
  if (!field.can_use_for_run && !field.can_save) return;
  // only the sdk offers either, and none is on at first
  auto* uses = Gtk::make_managed<Group>();
  const auto add = [&](const Glib::ustring& words, PrivateUse use) {
    auto* row = Gtk::make_managed<Row>(words);
    row->ShowWhole();
    row->SetSwitch(false, [this, index, use](bool on) { SetUse(index, Switched(use, on)); });
    uses->Add(*row);
    return row;
  };
  if (field.can_use_for_run)
    slot.run = add(T_("private_use_run", "Use for this run"), PrivateUse::Run);
  if (field.can_save) slot.save = add(T_("private_save", "Save to my vault"), PrivateUse::Save);
  column().append(*uses);
}

void PrivateInputSheet::SetUse(size_t index, PrivateUse use) {
  Slot& slot = slots_[index];
  slot.use = use;
  const auto set = [this, index](Row* row, PrivateUse of, bool on) {
    if (!row) return;
    row->SetSwitch(on, [this, index, of](bool now) { SetUse(index, Switched(of, now)); });
  };
  set(slot.run, PrivateUse::Run, use == PrivateUse::Run);
  set(slot.save, PrivateUse::Save, use == PrivateUse::Save);
}

void PrivateInputSheet::ShowPending(int64_t count) {
  if (!pending_) return;
  pending_->set_visible(1 < count);
  if (1 < count)
    pending_->set_text(
        Format(T_("private_more_waiting", "{} more waiting"), CountText(count - 1)));
}

// Once all of the request was on screen and every field has something in it.
void PrivateInputSheet::ShowSubmit() {
  if (!submit_) return;
  bool filled = true;
  for (const Slot& slot : slots_) {
    if (slot.field && *gtk_editable_get_text(GTK_EDITABLE(slot.field->gobj())) == '\0')
      filled = false;
  }
  SetAccept(*submit_, read_, filled);
}

// The bytes go from the field's own buffer to the sdk, which copies them, and the fields are
// empty after it. Where one can't be taken, nothing is kept.
void PrivateInputSheet::Submit() {
  if (!isRead()) return;
  std::shared_ptr<urnet::SidecarPrivateInputs> values;
  try {
    values = std::shared_ptr<urnet::SidecarPrivateInputs>(
        new urnet::SidecarPrivateInputs(urnet::newSidecarPrivateInputs()),
        [](urnet::SidecarPrivateInputs* made) {
          // what the controller took from it is gone from it, and the rest is wiped
          try {
            made->close();
          } catch (const std::exception&) {
          }
          delete made;
        });
    for (const Slot& slot : slots_) {
      if (!slot.field) {
        values->add(nullptr, 0, false, false);
        continue;
      }
      const char* typed = gtk_editable_get_text(GTK_EDITABLE(slot.field->gobj()));
      values->add(reinterpret_cast<const uint8_t*>(typed), static_cast<int32_t>(strlen(typed)),
                  slot.use == PrivateUse::Run, slot.use == PrivateUse::Save);
    }
  } catch (const std::exception&) {
    values = nullptr;
  }
  Clear();
  if (values && answers_.submit) answers_.submit(std::move(values));
}

// GTK's password buffer overwrites what it drops.
void PrivateInputSheet::Clear() {
  for (const Slot& slot : slots_) {
    if (slot.field) gtk_editable_set_text(GTK_EDITABLE(slot.field->gobj()), "");
  }
}

// ---- the part ------------------------------------------------------------------------------

class PrivateInput::Holder : public ControllerHolder<Controller, Controller::Snapshot> {
 public:
  using ControllerHolder::ControllerHolder;
};

PrivateInput::PrivateInput(const ScreenContext& context)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0), context_(context) {
  holder_ = std::make_unique<Holder>(context_.host.loops(), [this](const auto&) { Draw(); });
  // out of sight the controller stops, which leaves what waits where it is
  holder_->SetShown(get_mapped());
  sight_ = std::make_unique<InSight>(*this, [this](bool shown) {
    holder_->SetShown(shown);
    if (!shown) {
      request_ = nullptr;
      sheet_.reset();
      shown_ = {};
    }
  });
  connections_.push_back(context_.host.signal_sidecar().connect([this] { Follow(); }));
  connections_.push_back(context_.host.signal_state().connect([this] { Draw(); }));
  Follow();
}

PrivateInput::~PrivateInput() {
  for (sigc::connection& connection : connections_) connection.disconnect();
}

// A request belongs to the sidecar it came from.
void PrivateInput::Follow() {
  const Attached attached = context_.host.attached();
  if (attached.sidecar) {
    holder_->Open([attached] {
      return Controller(attached.sidecar->openHumanInputViewController());
    });
  } else {
    holder_->Close();
  }
  Draw();
}

void PrivateInput::Draw() {
  const auto snapshot = holder_->snapshot();
  const PrivateRequest* now = snapshot ? &snapshot->now : nullptr;
  const ShellState& state = context_.host.state();
  const bool locked = state.state == "locked" || state.reason == "locked";
  const PrivateShown shown = PrivateShownOf(now, locked || !get_mapped());
  if (shown != shown_) {
    shown_ = shown;
    request_ = nullptr;
    sheet_.reset();
    if (shown.kind == PrivateShown::Kind::Request) {
      const int64_t version = shown.version;
      auto sheet = std::make_unique<PrivateInputSheet>(
          *this, *now,
          PrivateInputSheet::Answers{
              [this, version](std::shared_ptr<urnet::SidecarPrivateInputs> values) {
                holder_->Act([version, values = std::move(values)](const Controller& c) {
                  (*c).submit(version, *values);
                });
              },
              [this, version] {
                holder_->Act([version](const Controller& c) { (*c).decline(version); });
              }});
      request_ = sheet.get();
      sheet_ = std::move(sheet);
    } else if (shown.kind == PrivateShown::Kind::Ended) {
      sheet_ = std::make_unique<LiveSheet>(
          *this, T_("private_ended", "Nothing was sent"),
          [this] { holder_->Act([](const Controller& c) { (*c).dismissEnded(); }); });
      sheet_->column().append(*MakeParagraph(EndedWords(shown.why)));
      sheet_->SetFoot(*MakeButton(ButtonKind::Primary,
                                  {T_("close", "Close"), [this] { sheet_->close(); }}));
    }
    if (sheet_) sheet_->present();
  }
  if (request_ && now) request_->ShowPending(now->pending_count);
}

#ifdef UR_DEVELOPER_SHELL
namespace {

// The dialog over an empty page, with values written here and nobody behind it.
class PrivateInputSample : public Screen {
 public:
  PrivateInputSample(const ScreenContext& context, const PrivateRequest& request)
      : Screen(context, T_("private_title", "Privacy")) {
    ShowsWithoutSidecar();
    signal_map().connect([this, request] {
      sheet_ = std::make_unique<PrivateInputSheet>(*this, request, PrivateInputSheet::Answers{});
      sheet_->present();
    });
  }

 private:
  std::unique_ptr<PrivateInputSheet> sheet_;
};

PrivateRequest Sample() {
  PrivateRequest request;
  request.version = request.request_version = 1;
  request.request_id = "sample";
  request.pending_count = 2;
  request.answer = urnet::SidecarHumanInputAnswerHere;
  request.can_submit = true;
  request.agent = "build-helper";
  request.task = "Publish the new release";
  request.call = "docker login -u acme --password-stdin <<< ⟦ask:password:Docker Hub password⟧";
  request.call_char_count = 78;
  request.tainted = true;
  request.destination = "https://index.docker.example:443";
  request.provider = "Example provider";
  request.label = "A1";
  request.egress = "direct";
  urnet::SidecarHumanInputField field;
  field.label = "Docker Hub password";
  field.can_use_for_run = field.can_save = true;
  request.fields = urnet::SidecarHumanInputFieldList{field};
  return request;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const PrivateRequest& request) {
    areas.AddPreview(name, {Section::Account,
                            {},
                            [request](const ScreenContext& context) -> Screen* {
                              return Gtk::make_managed<PrivateInputSample>(context, request);
                            }});
  };
  add("private-input", Sample());
  PrivateRequest unable = Sample();
  unable.answer = urnet::SidecarHumanInputAnswerUnavailable;
  unable.can_submit = false;
  add("private-input-unavailable", unable);
  PrivateRequest saved = Sample();
  saved.tainted = false;
  saved.pending_count = 1;
  saved.fields->at(0).saved = true;
  saved.fields->at(0).can_use_for_run = saved.fields->at(0).can_save = false;
  add("private-input-saved", saved);
  PrivateRequest other = Sample();
  other.fields->at(0).saved_for = "https://api.example.com:443";
  add("private-input-saved-for", other);
  PrivateRequest twice = Sample();
  twice.fields->at(0).saved_for = twice.destination;
  twice.unverified = twice.in_enclave = true;
  twice.destination_flag = urnet::SidecarHumanInputAddressLookalike;
  twice.resembles = "docker.com";
  add("private-input-again", twice);
  PrivateRequest odd = Sample();
  odd.destination = "http://192.0.2.7:8080";
  odd.destination_flag = urnet::SidecarHumanInputAddressPlainHttp;
  odd.hidden_count = 1;
  for (int i = 0; i < 30; ++i)
    odd.call += "\n  --label org.example.release.note.line=" + std::to_string(i);
  odd.call_char_count = static_cast<int64_t>(odd.call.size());
  add("private-input-long", odd);
}

}  // namespace
#endif

void AddPrivateInput(Areas& areas) {
  areas.AddPart("private_input", [](Gtk::Widget&, const ScreenContext& context) -> Gtk::Widget* {
    return Gtk::make_managed<PrivateInput>(context);
  });
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::settings
