// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ProviderKeySheet.hpp"

#include <cstring>
#include <utility>

#include "ApiKeysPresentation.hpp"
#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/ProviderKeyRules.hpp"
#include "sidecar/bot/compute/ProviderKeyWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarProviderKeysViewController;
using Step = urnet::SidecarProviderKeyStep;

static_assert(std::string_view(urnet::SidecarProviderKeyStepTerms) == "terms" &&
              std::string_view(urnet::SidecarProviderKeyStepWarning) == "warning" &&
              std::string_view(urnet::SidecarProviderKeyStepSaving) == "saving" &&
              std::string_view(urnet::SidecarProviderKeyListNone) == "none" &&
              std::string_view(urnet::SidecarProviderKeyListUnread) == "unread");

// the design's small size: a list of this many has no search
constexpr int64_t kSmallCount = 12;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

bool IsKind(const Step& step, const char* kind) { return step.kind == kind; }

bool IsRead(const Step& step) {
  return IsKind(step, urnet::SidecarProviderKeyStepTerms) ||
         IsKind(step, urnet::SidecarProviderKeyStepWarning);
}

// Its terms opened again from the key's page: there is nothing to say yes to.
bool OnlyReads(const Step& step) {
  return IsKind(step, urnet::SidecarProviderKeyStepTerms) &&
         step.act == urnet::SidecarProviderKeyActRead;
}

std::string TitleOf(const Step& step) {
  if (IsKind(step, urnet::SidecarProviderKeyStepConfirm)) {
    return Format(T_("provider_key_remove_title", "Remove your {} key from all your devices?"),
                  InSentence(Shown(step.name)));
  }
  if (step.name.empty()) return T_("provider_keys_add_address", "Add another address");
  return KeyTitle(step.name);
}

const char* TypedIn(Gtk::PasswordEntry& entry) {
  return gtk_editable_get_text(GTK_EDITABLE(entry.gobj()));
}

}  // namespace

// ---- what went wrong --------------------------------------------------------------------

KeyErrorView::KeyErrorView() : Gtk::Box(Gtk::Orientation::VERTICAL, 8) {
  append(message_);
  who_ = MakeNote({});
  append(*who_);
  said_ = MakeParagraph({});
  append(*said_);
  set_visible(false);
}

void KeyErrorView::Show(const std::string& words, const std::string& name,
                        const std::string& providerText, const std::optional<Action>& action) {
  message_.Show(words, action);
  const bool said = !words.empty() && !providerText.empty();
  who_->set_visible(said);
  said_->set_visible(said);
  if (said) {
    SetWords(*who_, Format(T_("provider_key_said", "{} said"), InSentence(Shown(name))));
    SetWords(*said_, Shown(providerText));
  }
  set_visible(!words.empty());
}

// ---- what a model costs -----------------------------------------------------------------

// As the person enters it, where nobody else says. Each edit goes to the controller, which
// says whether it is an amount.
class ProviderKeySheet::PriceSheet : public LiveSheet {
 public:
  PriceSheet(Gtk::Widget& over, const ModelRow& model, const ProviderKeysAct& act)
      : LiveSheet(over, Shown(model.title), {}) {
    using Kind = account::LineField::Kind;
    const auto field = [this](const Glib::ustring& label, Kind kind, const std::string& text) {
      auto* made = Gtk::make_managed<account::LineField>(label, kind);
      made->Fill(text);
      column().append(*made);
      return made;
    };
    auto* input = field(T_("provider_key_price_in", "Input, in dollars per million tokens"),
                        Kind::Exact, model.input_text);
    auto* output = field(T_("provider_key_price_out", "Output, in dollars per million tokens"),
                         Kind::Exact, model.output_text);
    input->onEdit = output->onEdit = [input, output, act, id = model.key](const std::string&) {
      if (input->text().empty() || output->text().empty()) return;
      act([id, in = input->text(), out = output->text()](const Controller& c) {
        c.setModelPrice(id, in, out);
      });
    };
    wrong_ = MakeNote(T_("provider_key_error_amount", "Enter an amount in dollars, such as 4.50."));
    column().append(*wrong_);
    auto* window = field(T_("provider_key_window", "Context window, in tokens"), Kind::Number,
                         model.window_assumed || model.window_token_count <= 0
                             ? std::string()
                             : std::to_string(model.window_token_count));
    if (model.window_assumed) window->SetPlaceholder(CountText(model.window_token_count));
    window->onEdit = [act, id = model.key](const std::string& text) {
      const int64_t count = g_ascii_strtoll(text.c_str(), nullptr, 10);
      if (count > 0) act([id, count](const Controller& c) { c.setModelWindow(id, count); });
    };
    foot_.Show({{ButtonKind::Primary, {T_("done", "Done"), [this] { close(); }}}});
    SetFoot(foot_);
    SetWrong(false);
  }
  void SetWrong(bool wrong) { wrong_->set_visible(wrong); }

 private:
  Gtk::Label* wrong_ = nullptr;
  Foot foot_;
};

// ---- the steps --------------------------------------------------------------------------

ProviderKeySheet::ProviderKeySheet(Gtk::Widget& over, ProviderKeysAct act)
    : LiveSheet(over, {}, [act] { act([](const Controller& c) { c.cancel(); }); }),
      act_(std::move(act)) {
  changed_ = MakeNote({});
  column().append(*changed_);
  column().append(error_);
  column().append(body_);
  SetFoot(foot_);
}

void ProviderKeySheet::Show(const Step& step, const urnet::SidecarProviderKeysSnapshot& keys) {
  step_ = step;
  if (IsAnother(step)) {
    page_ = KeyStepPage(step.kind, step.act, step.provider, step.text);
    Make(step);
  }
  SetHeading(TitleOf(step));
  SetHeld(KeyStepHeld(step.kind));
  changed_->set_visible(step.changed);
  SetWords(*changed_, IsRead(step)
                          ? T_("disclosures_changed",
                               "The text changed. Read it again before you acknowledge it.")
                          : T_("agent_prefs_moved",
                               "This was changed on another device. Here is what it is now."));
  const std::string reader = KeyReader(step);
  std::string error;
  if (IsKind(step, urnet::SidecarProviderKeyStepUnreachable)) {
    error = KeyErrorWords(urnet::SidecarProviderKeyErrorUnreachable, reader);
  } else if (!step.error_id.empty()) {
    error = KeyErrorWords(step.error_id, reader, step.other_name,
                          step.error_id == urnet::SidecarProviderKeyErrorManyModels
                              ? keys.model_max_count
                              : keys.address_max_count);
  } else if (key_ && step.key_again && !step.changed) {
    error = T_("provider_key_again", "Enter the key again.");
  }
  error_.Show(error, reader, step.provider_text);
  if (models_) DrawChoices(step);
  ShowFoot();
}

bool ProviderKeySheet::IsAnother(const Step& step) const {
  return KeyStepPage(step.kind, step.act, step.provider, step.text) != page_;
}

void ProviderKeySheet::Make(const Step& step) {
  // what the last one asked to be read is over, and its title goes back over the column
  if (!said_.empty() && foot_.primary()) SetAccept(*foot_.primary(), {}, true);
  said_.clear();
  price_.reset();
  if (key_) gtk_editable_set_text(GTK_EDITABLE(key_->gobj()), "");
  name_ = address_ = workspace_ = limit_ = added_ = nullptr;
  key_ = nullptr;
  noLimit_ = nullptr;
  search_ = nullptr;
  models_ = nullptr;
  add_ = nullptr;
  addButton_ = nullptr;
  loading_ = nullptr;
  limitNote_ = listNote_ = unpriced_ = nullptr;
  while (auto* child = body_.get_first_child()) body_.remove(*child);
  if (IsKind(step, urnet::SidecarProviderKeyStepAddress)) {
    MakeAddress(step);
  } else if (IsRead(step)) {
    MakeRead(step);
  } else if (IsKind(step, urnet::SidecarProviderKeyStepKey)) {
    MakeKey(step);
  } else if (IsKind(step, urnet::SidecarProviderKeyStepUnreachable)) {
    body_.append(
        *MakeNote(T_("provider_key_unreachable_save", "You can save the key unchecked.")));
  } else if (IsKind(step, urnet::SidecarProviderKeyStepChoices)) {
    MakeChoices(step);
  } else if (IsKind(step, urnet::SidecarProviderKeyStepConfirm)) {
    MakeQuestion(step);
  } else {
    MakeWait(step);
  }
}

void ProviderKeySheet::Say(const std::string& words) {
  body_.append(*MakeParagraph(words));
  said_ += words + "\n";
}

void ProviderKeySheet::MakeAddress(const Step& step) {
  using Kind = account::LineField::Kind;
  if (step.act != urnet::SidecarProviderKeyActReplace) {
    name_ = Gtk::make_managed<account::LineField>(T_("name_label", "Name"), Kind::Exact);
    name_->Fill(step.name);
    name_->onEdit = [this](const std::string&) { ShowFoot(); };
    body_.append(*name_);
    body_.append(*MakeNote(
        T_("provider_key_error_name", "Lowercase letters and digits, beginning with a letter")));
  }
  address_ =
      Gtk::make_managed<account::LineField>(T_("burner_address_label", "Address"), Kind::Address);
  address_->Fill(step.address);
  address_->onEdit = [this](const std::string&) { ShowFoot(); };
  body_.append(*address_);
  body_.append(*MakeNote(
      T_("provider_key_address_form", "Starts with https:// and often ends with /v1")));
  body_.child_focus(Gtk::DirectionType::TAB_FORWARD);
}

// Who reads what is sent there, or what a program costs: whole, in the words the core gives.
void ProviderKeySheet::MakeRead(const Step& step) {
  Say(Shown(step.text));
  const auto lines = [this](const Glib::ustring& title,
                            const std::optional<urnet::StringList>& list) {
    if (ValuesOf(list).empty()) return;
    body_.append(*MakeSectionTitle(title));
    for (const std::string& line : ValuesOf(list)) Say(Shown(line));
  };
  lines(T_("support_exposed", "Could be exposed"), step.exposed_lines);
  lines(T_("support_private", "Private"), step.private_lines);
  if (OnlyReads(step)) said_.clear();
}

void ProviderKeySheet::MakeKey(const Step& step) {
  auto* lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  auto* label = Gtk::make_managed<Gtk::Label>(TitleOf(step));
  label->add_css_class("ur-sc-detail");
  label->set_xalign(0);
  label->set_wrap(true);
  lines->append(*label);
  key_ = Gtk::make_managed<Gtk::PasswordEntry>();
  key_->set_show_peek_icon(true);
  key_->add_css_class("ur-input");
  key_->add_css_class("ur-sc-input");
  key_->set_direction(Gtk::TextDirection::LTR);
  kit::SetAccessibleLabel(*key_, TitleOf(step));
  // an input method learns nothing from it, shown or hidden
  if (GtkEditable* inside = gtk_editable_get_delegate(GTK_EDITABLE(key_->gobj()));
      GTK_IS_TEXT(inside)) {
    gtk_text_set_input_hints(
        GTK_TEXT(inside),
        static_cast<GtkInputHints>(GTK_INPUT_HINT_PRIVATE | GTK_INPUT_HINT_NO_SPELLCHECK |
                                   GTK_INPUT_HINT_NO_EMOJI));
  }
  key_->property_text().signal_changed().connect([this] { ShowFoot(); });
  // gtkmm has no signal for it before 4.18
  g_signal_connect(key_->gobj(), "activate",
                   G_CALLBACK(+[](GtkPasswordEntry*, gpointer sheet) {
                     static_cast<ProviderKeySheet*>(sheet)->SubmitKey();
                   }),
                   this);
  lines->append(*key_);
  body_.append(*lines);
  if (step.needs_workspace) {
    workspace_ = Gtk::make_managed<account::LineField>(T_("provider_key_workspace", "Workspace ID"),
                                                       account::LineField::Kind::Exact);
    workspace_->Fill(workspaceText_);
    workspace_->onEdit = [this](const std::string& text) { workspaceText_ = text; };
    workspace_->onEnter = [this] { SubmitKey(); };
    body_.append(*workspace_);
  }
  body_.append(*MakeNote(T_("provider_key_kept",
                            "Your devices keep this key encrypted. It is never shown again.")));
  if (!step.key_page_url.empty()) {
    auto* make = Gtk::make_managed<Group>();
    auto* row = Gtk::make_managed<Row>(
        Format(T_("provider_key_make", "Make a key at {}"), InSentence(Shown(step.name))));
    row->SetGo();
    row->OnPress([url = step.key_page_url] { ext_launch::OpenUri(url); });
    make->Add(*row);
    body_.append(*make);
  }
  body_.child_focus(Gtk::DirectionType::TAB_FORWARD);
}

void ProviderKeySheet::MakeWait(const Step& step) {
  if (IsKind(step, urnet::SidecarProviderKeyStepOpening)) {
    body_.append(*MakeSkeletonRows(3));
    return;
  }
  const std::string words = IsKind(step, urnet::SidecarProviderKeyStepSaving)
                                ? std::string(T_("provider_key_saving", "Saving"))
                                : Format(T_("provider_key_checking", "Checking with {}"),
                                         InSentence(Shown(KeyReader(step))));
  body_.append(*MakeStatus(Dot::Working, words));
  Announce(*this, words);
}

void ProviderKeySheet::MakeQuestion(const Step& step) {
  Say(Format(T_("provider_key_remove_body",
                "Your agents stop using it. It still works until you delete it at {}."),
             InSentence(Shown(KeyReader(step)))));
}

// The month's limit and the models on one page: with a limit, a model needs a price.
void ProviderKeySheet::MakeChoices(const Step& step) {
  using Kind = account::LineField::Kind;
  if (step.open) {
    body_.append(
        *MakeNote(T_("provider_key_open_address",
                     "This address answers without a key, so we couldn’t check yours.")));
  }
  limitText_ = step.limit_text;
  limit_ = Gtk::make_managed<account::LineField>(
      T_("provider_key_limit_field", "Monthly limit, in dollars"), Kind::Exact);
  limit_->Fill(limitText_);
  limit_->onEdit = [this](const std::string& text) {
    limitText_ = text;
    act_([text](const Controller& c) { c.setLimit(text); });
  };
  body_.append(*limit_);
  auto* no = Gtk::make_managed<Group>();
  noLimit_ = Gtk::make_managed<Row>(T_("provide_share_no_limit", "No limit"));
  no->Add(*noLimit_);
  body_.append(*no);
  limitNote_ =
      MakeNote(Format(T_("provider_key_limit_exact", "Set a limit at {} too. That one is exact."),
                      InSentence(Shown(KeyReader(step)))));
  body_.append(*limitNote_);

  body_.append(*MakeSectionTitle(T_("models_title", "Models")));
  query_.clear();
  search_ = MakeSearch(T_("provider_key_search", "Search models"), [this](const std::string& query) {
    if (query == query_) return;
    query_ = query;
    act_([query](const Controller& c) { c.setModelQuery(query); });
  });
  body_.append(*search_);
  models_ = Gtk::make_managed<KeyedGroup>();
  body_.append(*models_);
  loading_ = MakeSkeletonRows(2, 1);
  body_.append(*loading_);
  listNote_ = MakeNote(Format(
      T_("provider_key_list_none", "{} gave no list of models. Add them by name."),
      InSentence(Shown(KeyReader(step)))));
  body_.append(*listNote_);
  add_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  added_ = Gtk::make_managed<account::LineField>(T_("provider_key_model_name", "Model name"),
                                                 Kind::Exact);
  const auto add = [this] {
    const std::string name = added_->text();
    if (!HasText(name.c_str())) return;
    act_([name](const Controller& c) { c.addModel(name); });
    added_->Clear();
    addButton_->set_sensitive(false);
  };
  added_->onEnter = add;
  added_->onEdit = [this](const std::string& text) {
    addButton_->set_sensitive(HasText(text.c_str()));
  };
  add_->append(*added_);
  addButton_ = MakeButton(ButtonKind::Secondary, {T_("add", "Add"), add});
  addButton_->set_halign(Gtk::Align::START);
  addButton_->set_sensitive(false);
  add_->append(*addButton_);
  body_.append(*add_);
  unpriced_ =
      MakeNote(T_("provider_key_unpriced", "With a limit, a model without a price isn’t used."));
  body_.append(*unpriced_);
}

void ProviderKeySheet::DrawChoices(const Step& step) {
  limit_->set_visible(!step.no_limit);
  limitNote_->set_visible(!step.no_limit);
  noLimit_->SetSwitch(step.no_limit, [this](bool on) {
    act_([on, text = limitText_](const Controller& c) {
      if (on) {
        c.setNoLimit();
      } else {
        c.setLimit(text);
      }
    });
  });
  const auto& models = ValuesOf(step.models);
  search_->set_visible(step.model_count > kSmallCount || !query_.empty());
  std::vector<std::string> keys;
  std::vector<std::pair<size_t, bool>> lines;  // the model, and whether it is its price's row
  for (size_t i = 0; i < models.size(); ++i) {
    keys.push_back("model:" + models[i].key);
    lines.push_back({i, false});
    if (TakesPrice(models[i].chosen, models[i].price_known, models[i].price_is_persons)) {
      keys.push_back("price:" + models[i].key);
      lines.push_back({i, true});
    }
  }
  if (step.more_models) keys.push_back(" more");
  models_->Show(keys, [&](Row& row, size_t index) {
    row.ShowWhole();
    if (index == lines.size()) {
      row.SetTitle(T_("bot_run_show_more", "Show more"));
      row.SetValue(CountText(step.model_count - static_cast<int64_t>(models.size())));
      row.OnPress([this] { act_([](const Controller& c) { c.moreModels(); }); });
      return;
    }
    const ModelRow& model = models[lines[index].first];
    if (lines[index].second) {
      row.SetTitle(T_("provider_key_set_price", "Set the price"));
      row.SetGo();
      row.OnPress([this, model] {
        price_ = std::make_unique<PriceSheet>(*this, model, act_);
        price_->present();
      });
      return;
    }
    row.SetTitle(Shown(model.title));
    row.SetNote(model.can_choose ? KeyPriceWords(model)
                                 : std::string(T_("provider_key_no_tools",
                                                  "Can’t use tools, so agents can’t work with it")));
    row.SetSwitch(model.chosen, [this, id = model.key](bool on) {
      act_([id, on](const Controller& c) { c.setModel(id, on); });
    });
    row.set_sensitive(model.can_choose);
  });
  const bool byName = AddsModelsByName(step.list_state);
  loading_->set_visible(step.list_state == urnet::SidecarProviderKeyListLoading);
  listNote_->set_visible(byName);
  add_->set_visible(byName);
  unpriced_->set_visible(step.unpriced_count > 0);
  if (price_) price_->SetWrong(step.error_id == urnet::SidecarProviderKeyErrorAmount);
}

// The one act of the step, beside the way out of it.
void ProviderKeySheet::ShowFoot() {
  const FootButton leave{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }}};
  const auto act = [](const Glib::ustring& label, std::function<void()> run, bool enabled = true,
                      bool danger = false) {
    return FootButton{ButtonKind::Primary, {label, std::move(run), danger, enabled}};
  };
  const auto proceed = [this] { Proceed(); };
  std::vector<FootButton> buttons = {leave};
  if (OnlyReads(step_)) {
    buttons = {{ButtonKind::Secondary, {T_("done", "Done"), [this] { close(); }}}};
  } else if (IsKind(step_, urnet::SidecarProviderKeyStepAddress)) {
    const bool filled = address_ && HasText(address_->text().c_str()) &&
                        (!name_ || HasText(name_->text().c_str()));
    buttons.push_back(act(
        T_("continue_txt", "Continue"),
        [this] {
          act_([name = name_ ? name_->text() : step_.name,
                address = address_->text()](const Controller& c) { c.submitAddress(name, address); });
        },
        filled));
  } else if (IsKind(step_, urnet::SidecarProviderKeyStepTerms)) {
    buttons.push_back(act(T_("bot_run_understand", "I understand"), proceed));
  } else if (IsKind(step_, urnet::SidecarProviderKeyStepKey)) {
    buttons.push_back(act(T_("continue_txt", "Continue"), [this] { SubmitKey(); }, HasKey()));
  } else if (IsKind(step_, urnet::SidecarProviderKeyStepUnreachable)) {
    buttons = {{ButtonKind::Secondary, {T_("provider_key_save_unchecked", "Save unchecked"), proceed}},
               act(T_("try_again", "Try again"),
                   [this] { act_([](const Controller& c) { c.tryAgain(); }); })};
  } else if (IsKind(step_, urnet::SidecarProviderKeyStepChoices)) {
    buttons.push_back(act(T_("save", "Save"), proceed, step_.can_save));
  } else if (IsKind(step_, urnet::SidecarProviderKeyStepWarning)) {
    buttons.push_back(act(T_("turn_on", "Turn on"), proceed));
  } else if (IsKind(step_, urnet::SidecarProviderKeyStepConfirm)) {
    buttons.push_back(act(T_("remove", "Remove"), proceed, true, true));
  } else if (KeyStepHeld(step_.kind)) {
    buttons.clear();
  }
  foot_.Show(buttons);
  if (!said_.empty() && foot_.primary()) {
    SetAccept(*foot_.primary(), said_, !step_.revision.empty());
  }
}

void ProviderKeySheet::Proceed() {
  if (!isRead()) return;
  act_([revision = step_.revision](const Controller& c) { c.proceed(revision); });
}

bool ProviderKeySheet::HasKey() const { return key_ && HasText(TypedIn(*key_)); }

// The bytes leave the field for one buffer, which is wiped after the controller took them.
// Where the page has gone meanwhile nobody takes them, and they are wiped as well.
void ProviderKeySheet::SubmitKey() {
  if (!HasKey()) return;
  const std::shared_ptr<std::string> typed(new std::string(TypedIn(*key_)), [](std::string* key) {
    api_keys::Wipe(*key);
    delete key;
  });
  // GTK's password buffer overwrites what it drops
  gtk_editable_set_text(GTK_EDITABLE(key_->gobj()), "");
  act_([typed, workspace = workspace_ ? workspace_->text() : std::string()](const Controller& c) {
    c.submitKey(reinterpret_cast<const uint8_t*>(typed->data()),
                static_cast<int32_t>(typed->size()), workspace);
    api_keys::Wipe(*typed);
  });
}

void ShowKeyStep(std::unique_ptr<ProviderKeySheet>& sheet, Gtk::Widget& over,
                 const urnet::SidecarProviderKeysSnapshot* snapshot, const ProviderKeysAct& act) {
  const Step* step = snapshot && snapshot->step ? &*snapshot->step : nullptr;
  // closed by the person, and another act began before its end was heard of
  if (step && sheet && !sheet->get_visible() && sheet->IsAnother(*step)) sheet.reset();
  Keep(
      sheet, step != nullptr, [&] { return std::make_unique<ProviderKeySheet>(over, act); },
      [&](ProviderKeySheet& shown) { shown.Show(*step, *snapshot); });
}

}  // namespace urnw::sidecar::bot
