// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/SentBody.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/Written.hpp"

namespace urnw::sidecar::burner {

namespace shipped = urnw::kit;

using Block = urnet::SidecarMailBlock;
using Link = urnet::SidecarMailLink;

namespace {

constexpr int kBlockGap = 12;
constexpr int kItemGap = 6;  // an item keeps to the one above it
constexpr int kQuoteGap = 10;
constexpr int kListStep = 24;
constexpr int kListStepMost = 4;
constexpr int kUnknownHeight = 48;  // of a picture whose shape nobody says
constexpr size_t kHeldPictures = 6;

// A span in the platform's own markup, so the keyboard and a screen reader find its link.
// The link is named by its number: two may open the same place and say another.
std::string MarkupOf(const urnet::SidecarMailSpan& span, const std::string& words) {
  std::string text = Glib::Markup::escape_text(words);
  if (span.code) text = "<tt>" + text + "</tt>";
  if (span.strike) text = "<s>" + text + "</s>";
  if (span.italic) text = "<i>" + text + "</i>";
  if (span.bold) text = "<b>" + text + "</b>";
  if (!span.link) return text;
  std::string link = "<a href=\"" + std::to_string(span.link->number) + "\"";
  if (!span.link->host.empty()) {
    link += " title=\"" + std::string(Glib::Markup::escape_text(span.link->host)) + "\"";
  }
  return link + ">" + text + "</a>";
}

// Room for a picture at its own shape, never wider than it asks for or than the page.
class Frame : public Gtk::Widget {
 public:
  Frame() {
    add_css_class("ur-bn-picture");
    set_overflow(Gtk::Overflow::HIDDEN);
  }

  // 0 where nobody says.
  void SetShape(int width, int height) {
    width_ = width;
    height_ = height;
    queue_resize();
  }
  void SetTexture(Texture texture) {
    texture_ = std::move(texture);
    if (texture_) {
      const int width = gdk_texture_get_width(texture_.get());
      const int height = gdk_texture_get_height(texture_.get());
      // no larger than the message asks, or than it is, at its own shape
      const int shown = width_ > 0 ? width_ : width;
      SetShape(shown, std::max(1, static_cast<int>(std::lround(double(shown) * height / width))));
    }
    queue_draw();
  }
  bool holds() const { return texture_ != nullptr; }

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override {
    return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
  }
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override {
    minimumBaseline = naturalBaseline = -1;
    const bool shaped = width_ > 0 && height_ > 0;
    if (orientation == Gtk::Orientation::HORIZONTAL) {
      minimum = 0;
      natural = shaped ? width_ : 2 * kUnknownHeight;
      return;
    }
    const int width = forSize < 0 ? width_ : std::min(forSize, width_);
    minimum = natural =
        shaped ? std::max(1, static_cast<int>(std::lround(double(width) * height_ / width_)))
               : kUnknownHeight;
  }
  void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override {
    if (!texture_) return;
    gdk_paintable_snapshot(GDK_PAINTABLE(texture_.get()), GDK_SNAPSHOT(snapshot->gobj()),
                           get_width(), get_height());
  }

 private:
  int width_ = 0;
  int height_ = 0;
  Texture texture_;
};

}  // namespace

Texture TextureOf(const urnet::SidecarMailPictureCopy& copy) {
  if (copy.data.empty()) return nullptr;
  gsize size = 0;
  guchar* data = g_base64_decode(copy.data.c_str(), &size);
  GBytes* bytes = g_bytes_new_take(data, size);
  GdkTexture* texture = gdk_texture_new_from_bytes(bytes, nullptr);
  g_bytes_unref(bytes);
  if (!texture) return nullptr;
  return Texture(texture, [](GdkTexture* held) { g_object_unref(held); });
}

// A picture's place: the picture, room for one on its way, or the sender's words for it.
class SentPicture : public Gtk::Box {
 public:
  SentPicture(const Block& block, std::function<void(const Link&)> follow,
              std::function<void()> retry)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0),
        picture_(*block.picture),
        link_(block.link),
        follow_(std::move(follow)) {
    set_halign(Gtk::Align::START);
    const std::string said = SanitizeExternalDisplayText(picture_.text);
    const std::string name = said.empty() ? T_("burner_image", "Image") : said;
    frame_ = Gtk::make_managed<Frame>();
    frame_->SetShape(static_cast<int>(picture_.width), static_cast<int>(picture_.height));
    if (link_) {
      auto* open = Gtk::make_managed<Gtk::Button>();
      open->set_child(*frame_);
      open->add_css_class("ur-bn-picturelink");
      open->signal_clicked().connect([this] { follow_(*link_); });
      shipped::MarkDecorative(*frame_);
      shipped::SetAccessibleLabel(*open, name);
      open->set_tooltip_text(SanitizeExternalDisplayText(link_->host));
      shown_ = open;
    } else {
      g_object_set(frame_->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_IMG, nullptr);
      shipped::SetAccessibleLabel(*frame_, name);
      shown_ = frame_;
    }
    append(*shown_);

    words_ = MakeWritten("ur-sc-detail");
    if (link_) {
      urnet::SidecarMailSpan span;
      span.link = link_;
      words_->set_markup(MarkupOf(span, name));
      words_->set_focusable(true);
      words_->signal_activate_link().connect(
          [this](const Glib::ustring&) {
            follow_(*link_);
            return true;
          },
          false);
    } else {
      words_->set_text(name);
    }
    append(*words_);

    failed_ = MakeNote(T_("burner_image_failed", "This image couldn’t be loaded."));
    failed_->set_margin(0);
    append(*failed_);
    again_ = MakeButton(ButtonKind::Text, {T_("retry", "Retry"), [this, retry = std::move(retry)] {
                                             state_ = State::Waiting;
                                             Draw();
                                             retry();
                                           }});
    Flush(*again_);
    append(*again_);
    // one that came with the message needs no asking
    if (picture_.inside) state_ = State::Waiting;
    Draw();
  }

  int64_t number() const { return picture_.number; }
  bool waits() const { return state_ == State::Waiting; }
  bool holds() const { return frame_->holds(); }

  // The person asked for the pictures on the web, once more for those that did not come.
  void Load() {
    if (picture_.inside || (state_ != State::Unasked && state_ != State::Failed)) return;
    state_ = State::Waiting;
    Draw();
  }
  void Take(Texture texture, bool refused) {
    state_ = texture ? State::Shown : refused ? State::Refused : State::Failed;
    if (texture) frame_->SetTexture(std::move(texture));
    Draw();
  }
  // It is far from what shows: its room stays, and it is read again as it comes back.
  void Leave() {
    frame_->SetTexture(nullptr);
    state_ = State::Waiting;
  }

 private:
  enum class State { Unasked, Waiting, Shown, Refused, Failed };

  void Draw() {
    const bool here = state_ == State::Waiting || state_ == State::Shown;
    const bool tries = state_ == State::Failed && picture_.inside;
    // one on the web that has no words and opens nothing says nothing
    const bool says = picture_.inside || !picture_.text.empty() || link_;
    shown_->set_visible(here);
    failed_->set_visible(tries);
    again_->set_visible(tries);
    words_->set_visible(!here && !tries && says);
    set_visible(here || tries || says);
  }

  const urnet::SidecarMailPicture picture_;
  const std::optional<Link> link_;
  const std::function<void(const Link&)> follow_;
  State state_ = State::Unasked;
  Frame* frame_ = nullptr;
  Gtk::Widget* shown_ = nullptr;
  Gtk::Label* words_ = nullptr;
  Gtk::Label* failed_ = nullptr;
  Gtk::Button* again_ = nullptr;
};

SentBody::SentBody() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  signal_map().connect([this] {
    scroller_ = gtk_widget_get_ancestor(GTK_WIDGET(gobj()), GTK_TYPE_SCROLLED_WINDOW);
    if (scroller_) {
      const auto place =
          Glib::wrap(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller_)), true);
      scrolled_.push_back(place->signal_value_changed().connect([this] { LookSoon(); }));
      scrolled_.push_back(place->signal_changed().connect([this] { LookSoon(); }));
    }
    LookSoon();
  });
  signal_unmap().connect([this] {
    for (auto& connection : scrolled_) connection.disconnect();
    scrolled_.clear();
    scroller_ = nullptr;
    // what is on its way may never come: it is asked for again as the page is back
    reading_ = nullptr;
    ++question_;
  });
}

SentBody::~SentBody() {
  for (auto& connection : scrolled_) connection.disconnect();
}

void SentBody::Show(const std::vector<Block>& blocks) {
  while (auto* child = get_first_child()) remove(*child);
  links_.clear();
  pictures_.clear();
  reading_ = nullptr;
  ++question_;
  const Block* before = nullptr;
  for (const Block& block : blocks) {
    if (block.kind == urnet::SidecarMailBlockPicture && !block.picture) continue;
    const bool item = block.list > 0;
    const int gap = !before ? 0 : item && before->list > 0 ? kItemGap : kBlockGap;
    const auto side = block.right_to_left ? Gtk::TextDirection::RTL : Gtk::TextDirection::LTR;
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL);
    line->set_direction(side);
    // the line down the side of a quote, one for each it is inside of, whole from block to
    // block where they start on the same side
    const int64_t joined = before && before->right_to_left == block.right_to_left
                               ? std::min(before->quote, block.quote)
                               : 0;
    for (int64_t i = 0; i < block.quote; ++i) {
      auto* bar = Gtk::make_managed<Gtk::Box>();
      bar->set_direction(side);
      bar->add_css_class("ur-bn-quote");
      bar->set_margin_top(i < joined ? 0 : gap);
      bar->set_margin_end(kQuoteGap);
      line->append(*bar);
    }
    if (item) {
      auto* mark = Gtk::make_managed<Gtk::Label>();
      mark->add_css_class("ur-sc-body");
      if (block.quote > 0) mark->add_css_class("ur-bn-quoted");
      mark->set_direction(side);
      mark->set_size_request(kListStep, -1);
      mark->set_margin_start(
          kListStep * static_cast<int>(std::clamp<int64_t>(block.list - 1, 0, kListStepMost)));
      mark->set_margin_top(gap);
      mark->set_xalign(0);
      mark->set_valign(Gtk::Align::START);
      // the item's own paragraphs keep the place of its mark
      if (block.kind == urnet::SidecarMailBlockItem) {
        mark->set_text(block.number > 0 ? CountText(block.number) + ". " : "\u2022");
      }
      line->append(*mark);
    }
    auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL);
    content->set_direction(side);
    content->set_margin_top(gap);
    content->set_hexpand(true);
    if (block.kind == urnet::SidecarMailBlockRule) {
      content->append(*Gtk::make_managed<Gtk::Separator>());
    } else if (block.kind == urnet::SidecarMailBlockPicture) {
      auto* picture = Gtk::make_managed<SentPicture>(
          block, [this](const Link& link) { Follow(link); }, [this] { LookSoon(); });
      picture->set_direction(side);
      if (webLoad_ > 0) picture->Load();
      pictures_.push_back(picture);
      content->append(*picture);
    } else {
      AddText(*content, block);
    }
    line->append(*content);
    append(*line);
    before = &block;
  }
  LookSoon();
}

void SentBody::AddText(Gtk::Box& into, const Block& block) {
  static const std::vector<urnet::SidecarMailSpan> kNone;
  const auto& spans = block.spans ? *block.spans : kNone;
  std::vector<std::string> words;
  for (const auto& span : spans) {
    words.push_back(SanitizeExternalDisplayText(span.text));
    if (span.link) links_[span.link->number] = *span.link;
  }
  const bool heading = block.kind == urnet::SidecarMailBlockHeading;
  const bool large = heading && block.level <= 2;
  // a line of digits alone stands apart, since a label reads from one side
  for (const TextRun& run : RunsOf(words)) {
    auto* label = MakeWritten(large ? "ur-sc-heading" : "ur-sc-body");
    if (heading) {
      if (!large) label->add_css_class("ur-bn-strong");
      g_object_set(label->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
      gtk_accessible_update_property(GTK_ACCESSIBLE(label->gobj()), GTK_ACCESSIBLE_PROPERTY_LEVEL,
                                     static_cast<int>(std::clamp<int64_t>(block.level, 1, 6)), -1);
    }
    if (block.kind == urnet::SidecarMailBlockPre) label->add_css_class("ur-bn-pre");
    if (block.quote > 0) label->add_css_class("ur-bn-quoted");
    ShowDigits(*label, run.digits);
    std::string markup;
    bool links = false;
    for (const auto& [at, text] : run.pieces) {
      markup += MarkupOf(spans[at], text);
      links = links || spans[at].link.has_value();
    }
    label->set_markup(markup);
    // the block's side is the sdk's: one with no letters has that of the block before it
    StandAt(*label, block.right_to_left);
    label->set_focusable(links);
    label->signal_activate_link().connect(
        [this](const Glib::ustring& number) {
          const auto link = links_.find(g_ascii_strtoll(number.c_str(), nullptr, 10));
          if (link != links_.end()) Follow(link->second);
          return true;
        },
        false);
    into.append(*label);
  }
}

void SentBody::Follow(const Link& link) {
  // not within the label's own press
  Glib::signal_idle().connect_once(sigc::track_object(
      [this, link] {
        if (onLink) onLink(link);
      },
      *this));
}

void SentBody::SetWebLoad(int64_t load) {
  if (load == webLoad_) return;
  const bool more = load > webLoad_;
  webLoad_ = load;
  if (!more) return;
  for (SentPicture* picture : pictures_) picture->Load();
  LookSoon();
}

// Where each stands is known once the page is laid out.
void SentBody::LookSoon() {
  looking_.Once(*this, [this] { Look(); });
}

bool SentBody::Near(const Gtk::Widget& widget) const {
  if (!scroller_) return true;
  graphene_rect_t bounds;
  if (!gtk_widget_compute_bounds(const_cast<GtkWidget*>(widget.gobj()), scroller_, &bounds)) {
    return false;
  }
  const float page = static_cast<float>(gtk_widget_get_height(scroller_));
  return bounds.origin.y < 2 * page && bounds.origin.y + bounds.size.height > -page;
}

void SentBody::Look() {
  if (reading_ || !onRead || !get_mapped()) return;
  const auto next = std::find_if(pictures_.begin(), pictures_.end(), [this](SentPicture* picture) {
    return picture->waits() && picture->get_visible() && Near(*picture);
  });
  if (next == pictures_.end()) return;
  reading_ = *next;
  onRead(reading_->number(), [this, alive = std::weak_ptr<bool>(alive_), question = ++question_](
                                 Texture picture, bool refused) {
    if (alive.expired() || question != question_ || !reading_) return;
    std::exchange(reading_, nullptr)->Take(std::move(picture), refused);
    // only those near what shows stay held
    size_t held = std::count_if(pictures_.begin(), pictures_.end(),
                                [](const SentPicture* shown) { return shown->holds(); });
    for (SentPicture* shown : pictures_) {
      if (held <= kHeldPictures) break;
      if (!shown->holds() || Near(*shown)) continue;
      shown->Leave();
      --held;
    }
    LookSoon();
  });
}

}  // namespace urnw::sidecar::burner
