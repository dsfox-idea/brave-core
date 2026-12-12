/* Copyright (c) 2023 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/views/omnibox/brave_omnibox_view_views.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "base/auto_reset.h"
#include "base/functional/callback.h"
#include "base/i18n/break_iterator.h"
#include "base/i18n/rtl.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "brave/app/brave_command_ids.h"
#include "brave/browser/brave_browser_features.h"
#include "brave/browser/ui/browser_commands.h"
#include "brave/browser/ui/color/brave_color_id.h"
#include "brave/browser/ui/color/brave_color_mixer.h"
#include "brave/components/omnibox/browser/growser_secondary_search.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/omnibox/clipboard_utils.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_placeholder_util.h"
#include "chrome/grit/generated_resources.h"
#include "components/omnibox/browser/autocomplete_controller.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/location_bar_model.h"
#include "components/omnibox/browser/omnibox_client.h"
#include "components/omnibox/browser/omnibox_popup_selection.h"
#include "components/omnibox/browser/page_classification_functions.h"
#include "components/search_engines/template_url_service.h"
#include "components/security_state/core/security_state.h"
#include "components/url_formatter/elide_url.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/unistr.h"
#include "third_party/icu/source/i18n/unicode/uspoof.h"
#include "ui/base/clipboard/clipboard.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/range/range.h"
#include "ui/gfx/render_text.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/text_elider.h"
#include "ui/gfx/text_utils.h"
#include "url/origin.h"

namespace {

bool HasMultipleWords(std::u16string_view text) {
  base::i18n::BreakIterator words(text, base::i18n::BreakIterator::BREAK_WORD);
  if (!words.Init()) {
    return false;
  }
  int count = 0;
  while (words.Advance()) {
    if (words.IsWord() && ++count == 2) {
      return true;
    }
  }
  return false;
}

bool CanShowPageTitle(std::u16string_view title) {
  if (!HasMultipleWords(title) || std::ranges::any_of(title, [](char16_t ch) {
        return u_hasBinaryProperty(ch, UCHAR_BIDI_CONTROL);
      })) {
    return false;
  }

  // Compare visually equivalent text so look-alike punctuation cannot make a
  // title resemble a domain or URL path. Keep the original text for painting.
  static const base::NoDestructor<
      std::unique_ptr<USpoofChecker, decltype(&uspoof_close)>>
      checker([] {
        UErrorCode status = U_ZERO_ERROR;
        return std::unique_ptr<USpoofChecker, decltype(&uspoof_close)>(
            uspoof_open(&status), &uspoof_close);
      }());
  if (!*checker) {
    return false;
  }
  UErrorCode status = U_ZERO_ERROR;
  icu::UnicodeString skeleton;
  uspoof_getSkeletonUnicodeString(
      checker->get(), 0,
      icu::UnicodeString(false, title.data(),
                         base::checked_cast<int32_t>(title.size())),
      skeleton, &status);
  if (U_FAILURE(status) || skeleton.isEmpty()) {
    return false;
  }
  const std::u16string_view comparable(skeleton.getBuffer(), skeleton.length());
  constexpr std::u16string_view kPathSeparators = u"/\\\u2044\u2215";
  // ICU represents the ideographic full stop U+3002 as a low ring U+02F3
  // in the skeleton. IDNA treats the original character as a domain dot.
  constexpr std::u16string_view kDomainSeparators =
      u".\u02F3\u2024\u2E31\u3002\uFE52\uFF0E\uFF61";
  if (comparable.find_first_of(kPathSeparators) != std::u16string_view::npos ||
      kDomainSeparators.contains(comparable.front())) {
    return false;
  }
  // A period next to a space or ending a sentence remains ordinary prose.
  for (size_t dot = comparable.find_first_of(kDomainSeparators);
       dot != std::u16string_view::npos;
       dot = comparable.find_first_of(kDomainSeparators, dot + 1)) {
    if (dot > 0 && dot + 1 < comparable.size() && comparable[dot - 1] != u' ' &&
        comparable[dot + 1] != u' ') {
      return false;
    }
  }
  return true;
}

SkColor GetAddressTextColor(const ui::ColorProvider& colors,
                            SkColor background) {
  const SkColor color = colors.GetColor(kColorBraveOmniboxAddressText);
  if (HasDarkChromeIconColors(&colors)) {
    return color_utils::BlendForMinContrast(color, background).color;
  }
  return color;
}

void BraveUpdateContextMenu(ui::SimpleMenuModel* menu_contents, GURL url) {
  if (!url.SchemeIsHTTPOrHTTPS())
    return;
  std::optional<size_t> copy_position = menu_contents->GetIndexOfCommandId(
      std::to_underlying(ui::TouchEditable::MenuCommands::kCopy));
  if (!copy_position)
    return;
  menu_contents->InsertItemWithStringIdAt(
      copy_position.value() + 1, IDC_COPY_CLEAN_LINK, IDS_COPY_CLEAN_LINK);
}
}  // namespace

BraveOmniboxViewViews::BraveOmniboxViewViews(bool popup_window_mode,
                                             OmniboxController* controller,
                                             LocationBarView* location_bar_view,
                                             const gfx::FontList& font_list)
    : OmniboxViewViews(popup_window_mode,
                       controller,
                       location_bar_view,
                       font_list),
      location_bar_(location_bar_view) {
  if (!popup_window_mode && !IsFullWebUIOmnibox()) {
    controller->autocomplete_controller()->EnableGrowserSecondarySearch();
  }
}

BraveOmniboxViewViews::~BraveOmniboxViewViews() = default;

bool BraveOmniboxViewViews::HandleKeyEvent(views::Textfield* sender,
                                          const ui::KeyEvent& event) {
  if (event.type() == ui::EventType::kKeyPressed &&
      event.key_code() == ui::VKEY_RETURN && event.IsShiftDown() &&
      !event.IsControlDown() && !event.IsCommandDown() && !event.IsAltDown() &&
      !event.IsAltGrDown() && !IsIMEComposing() && controller()->IsPopupOpen() &&
      controller()->edit_model()->user_input_in_progress()) {
    const auto& result = controller()->autocomplete_controller()->result();
    constexpr size_t kSecondaryLine = 1;
    const auto selection = controller()->edit_model()->GetPopupSelection();
    if (selection.state == OmniboxPopupSelection::LineState::kNormal &&
        (selection.line <= kSecondaryLine ||
         selection.line == OmniboxPopupSelection::kNoMatch) &&
        result.size() > kSecondaryLine &&
        brave::IsGrowserSecondarySearchMatch(result.match_at(kSecondaryLine))) {
      controller()->edit_model()->OpenSelection(
          OmniboxPopupSelection(kSecondaryLine), event.time_stamp(),
          ui::mojom::WindowOpenDisposition::kCurrentTab, /*via_keyboard=*/true);
      return true;
    }
  }
  return OmniboxViewViews::HandleKeyEvent(sender, event);
}

std::optional<BraveOmniboxViewViews::RestingAddress>
BraveOmniboxViewViews::GetRestingAddress(bool hovered) const {
  if (!location_bar_ || GetReadOnly() || HasFocus() || hovered ||
      IsFullWebUIOmnibox() || controller()->edit_model()->has_focus() ||
      controller()->edit_model()->user_input_in_progress() ||
      controller()->IsPopupOpen()) {
    return std::nullopt;
  }

  auto* model = location_bar_->GetLocationBarModel();
  auto* contents = location_bar_->GetWebContents();
  if (!model || !contents || !model->ShouldDisplayURL() ||
      model->ShouldPreventElision()) {
    return std::nullopt;
  }
  const auto security_level = model->GetSecurityLevel();
  if (security_level == security_state::DANGEROUS ||
      security_level == security_state::WARNING) {
    return std::nullopt;
  }

  const auto& url = contents->GetLastCommittedURL();
  if (!url.SchemeIsHTTPOrHTTPS() || url != contents->GetVisibleURL() ||
      url != model->GetURL()) {
    return std::nullopt;
  }

  auto host = url_formatter::FormatOriginForSecurityDisplay(
      url::Origin::Create(url),
      url_formatter::SchemeDisplay::OMIT_HTTP_AND_HTTPS);
  if (host.empty()) {
    return std::nullopt;
  }

  // Match the native field's www. elision without changing the trusted origin
  // formatting or removing www. when it is part of the site's domain.
  constexpr std::u16string_view kWwwPrefix = u"www.";
  if (host.starts_with(kWwwPrefix)) {
    const auto display_url = model->GetURLForDisplay();
    std::u16string_view displayed_host(display_url);
    for (const auto scheme :
         {std::u16string_view(u"https://"), std::u16string_view(u"http://")}) {
      if (displayed_host.starts_with(scheme)) {
        displayed_host.remove_prefix(scheme.size());
        break;
      }
    }
    displayed_host =
        displayed_host.substr(0, displayed_host.find_first_of(u"/?#"));
    if (displayed_host == std::u16string_view(host).substr(kWwwPrefix.size())) {
      host.erase(0, kWwwPrefix.size());
    }
  }

  // Show just the domain while loading or on a bare site address. Read the
  // document title directly so a fallback URL never appears as a title.
  const bool bare_site =
      url.path() == "/" && !url.has_query() && !url.has_ref();
  const auto* entry = contents->GetController().GetLastCommittedEntry();
  if (security_level != security_state::SECURE || contents->IsLoading() ||
      bare_site || !entry) {
    return RestingAddress{std::move(host), {}};
  }

  auto title = base::CollapseWhitespace(
      entry->GetTitle(), /*trim_sequences_with_line_breaks=*/false);
  if (!CanShowPageTitle(title)) {
    return RestingAddress{std::move(host), {}};
  }
  base::i18n::SanitizeUserSuppliedString(&title);
  return RestingAddress{std::move(host), std::move(title)};
}

void BraveOmniboxViewViews::OnPaint(gfx::Canvas* canvas) {
  if (PaintRestingNtpPlaceholder(canvas)) {
    return;
  }
  const auto address = GetRestingAddress(IsMouseHovered());
  if (!address || !PaintRestingAddress(canvas, *address)) {
    OmniboxViewViews::OnPaint(canvas);
  }
}

bool BraveOmniboxViewViews::PaintRestingNtpPlaceholder(gfx::Canvas* canvas) {
  const auto* colors = GetColorProvider();
  const auto* model = controller()->edit_model();
  if (!HasDarkChromeIconColors(colors) || IsFullWebUIOmnibox() || HasFocus() ||
      model->has_focus() || model->user_input_in_progress() ||
      !ShouldShowPlaceholderText() ||
      !omnibox::IsNTPPage(model->GetPageClassification()) ||
      omnibox::ShouldUseDimPlaceholderColor(*controller())) {
    return false;
  }

  {
    base::AutoReset<bool> suppress_placeholder(&suppress_native_ntp_placeholder_,
                                               true);
    OmniboxViewViews::OnPaint(canvas);
  }

  const auto bounds = GetRenderText()->display_rect();
  gfx::ScopedCanvas scoped_canvas(canvas);
  canvas->ClipRect(bounds);
  const SkColor background = GetBackgroundColor();
  int flags = placeholder_text_draw_flags();
  if (SkColorGetA(background) != SK_AlphaOPAQUE) {
    flags |= gfx::Canvas::NO_SUBPIXEL_RENDERING;
  }
  canvas->DrawStringRectWithFlags(
      GetPlaceholderText(), GetFontList(),
      GetAddressTextColor(*colors, background), bounds, flags);
  return true;
}

bool BraveOmniboxViewViews::ShouldShowPlaceholderText() const {
  return !suppress_native_ntp_placeholder_ &&
         OmniboxViewViews::ShouldShowPlaceholderText();
}

bool BraveOmniboxViewViews::PaintRestingAddress(gfx::Canvas* canvas,
                                                const RestingAddress& address) {
  const auto* native_text = GetRenderText();
  auto bounds = native_text->display_rect();
  const auto& font = GetFontList();
  const auto alignment = native_text->horizontal_alignment();
  auto host_text = gfx::RenderText::CreateRenderText();
  host_text->SetFontList(font);
  host_text->SetCursorEnabled(false);
  host_text->SetDirectionalityMode(gfx::DIRECTIONALITY_AS_URL);
  host_text->SetText(address.host);
  const int host_width = host_text->GetStringSize().width();
  if (host_width > bounds.width()) {
    // Let the native URL field handle narrow widths and URL elision.
    return false;
  }

  // Replace only the resting paint. Editing, cursor and selection painting
  // still run through OmniboxViewViews::OnPaint.
  views::View::OnPaint(canvas);
  const SkColor color =
      GetAddressTextColor(*GetColorProvider(), GetBackgroundColor());
  host_text->SetColor(color);
  host_text->SetHorizontalAlignment(alignment);
  host_text->SetDisplayRect(bounds);
  host_text->Draw(canvas);

  // Render the title in separate bounds with extra space around the slash.
  if (address.title.empty()) {
    return true;
  }
  constexpr std::u16string_view kTitleSeparator = u" / ";
  const int separator_width = gfx::GetStringWidth(kTitleSeparator, font);
  if (bounds.width() - host_width - separator_width <
      gfx::GetStringWidth(u"\u2026", font)) {
    return true;
  }

  const bool right_aligned = alignment == gfx::ALIGN_RIGHT;
  auto separator_bounds = bounds;
  separator_bounds.set_width(separator_width);
  separator_bounds.set_x(right_aligned
                             ? bounds.right() - host_width - separator_width
                             : bounds.x() + host_width);
  canvas->DrawStringRectWithFlags(
      kTitleSeparator, font, color, separator_bounds,
      gfx::Canvas::TEXT_ALIGN_LEFT | gfx::Canvas::NO_ELLIPSIS);
  const int fixed_width = host_width + separator_width;
  bounds.Inset(right_aligned ? gfx::Insets::TLBR(0, 0, 0, fixed_width)
                             : gfx::Insets::TLBR(0, fixed_width, 0, 0));
  canvas->DrawStringRectWithFlags(address.title, font, color, bounds,
                                  right_aligned ? gfx::Canvas::TEXT_ALIGN_RIGHT
                                                : gfx::Canvas::TEXT_ALIGN_LEFT);
  return true;
}

void BraveOmniboxViewViews::OnMouseEntered(const ui::MouseEvent& event) {
  OmniboxViewViews::OnMouseEntered(event);
  SchedulePaint();
}

void BraveOmniboxViewViews::OnMouseExited(const ui::MouseEvent& event) {
  OmniboxViewViews::OnMouseExited(event);
  SchedulePaint();
}

void BraveOmniboxViewViews::OnFocus() {
  OmniboxViewViews::OnFocus();
  EmphasizeURLComponents();
}

void BraveOmniboxViewViews::OnBlur() {
  OmniboxViewViews::OnBlur();
  if (GetColorProvider()) {
    EmphasizeURLComponents();
  }
}

void BraveOmniboxViewViews::SetEmphasis(bool /*emphasize*/,
                                       const gfx::Range& range) {
  // Chromium applies certificate warning styling separately.
  const auto* model = controller()->edit_model();
  const bool editing =
      HasFocus() || model->has_focus() || model->user_input_in_progress();
  const auto* colors = GetColorProvider();
  const SkColor color = editing
                            ? colors->GetColor(kColorOmniboxText)
                            : GetAddressTextColor(*colors, GetBackgroundColor());
  if (range.IsValid()) {
    ApplyColor(color, range);
  } else {
    SetColor(color);
  }
}

std::optional<GURL> BraveOmniboxViewViews::GetURLToCopy() {
  GURL url;
  bool write_url = false;
  auto selected_text = std::u16string(GetSelectedText());
  controller()->edit_model()->AdjustTextForCopy(
      GetSelectedRange().GetMin(), &selected_text, &url, &write_url);
  if (!write_url) {
    return std::nullopt;
  }
  return url;
}

bool BraveOmniboxViewViews::SelectedTextIsURL() {
  return GetURLToCopy().has_value();
}

void BraveOmniboxViewViews::CleanAndCopySelectedURL() {
  auto url_to_copy = GetURLToCopy();
  if (!url_to_copy.has_value()) {
    return;
  }
  CopySanitizedURL(url_to_copy.value());
}

void BraveOmniboxViewViews::CopySanitizedURL(const GURL& url) {
  OnBeforePossibleChange();
  brave::CopySanitizedURL(GetLastActiveBrowserWindowInterfaceWithAnyProfile(),
                          url);
  OnAfterPossibleChange(true);
}

#if BUILDFLAG(IS_WIN)
bool BraveOmniboxViewViews::AcceleratorPressed(
    const ui::Accelerator& accelerator) {
  if (!base::FeatureList::IsEnabled(features::kBraveCopyCleanLinkByDefault)) {
    return OmniboxViewViews::AcceleratorPressed(accelerator);
  }

  ui::KeyEvent event(
      accelerator.key_state() == ui::Accelerator::KeyState::PRESSED
          ? ui::EventType::kKeyPressed
          : ui::EventType::kKeyReleased,
      accelerator.key_code(), accelerator.modifiers());
  auto command = GetCommandForKeyEvent(event);
  auto url_to_copy = GetURLToCopy();
  if ((GetTextInputType() != ui::TEXT_INPUT_TYPE_PASSWORD) &&
      (command != ui::TextEditCommand::COPY)) {
    return OmniboxViewViews::AcceleratorPressed(accelerator);
  }
  if (!url_to_copy.has_value()) {
    return OmniboxViewViews::AcceleratorPressed(accelerator);
  }
  CopySanitizedURL(url_to_copy.value());
  return true;
}
#endif  // BUILDFLAG(IS_WIN)

bool BraveOmniboxViewViews::GetAcceleratorForCommandId(
    int command_id,
    ui::Accelerator* accelerator) const {
  if (base::FeatureList::IsEnabled(features::kBraveCopyCleanLinkByDefault)) {
    bool is_url = const_cast<BraveOmniboxViewViews*>(this)->SelectedTextIsURL();
    if (is_url) {
      if (command_id ==
          std::to_underlying(ui::TouchEditable::MenuCommands::kCopy)) {
        return false;
      }
      if (command_id == IDC_COPY_CLEAN_LINK) {
        *accelerator = ui::Accelerator(ui::VKEY_C, ui::EF_PLATFORM_ACCELERATOR);
        return true;
      }
    }
  }
  return OmniboxViewViews::GetAcceleratorForCommandId(command_id, accelerator);
}

#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC)
void BraveOmniboxViewViews::ExecuteTextEditCommand(
    ui::TextEditCommand command) {
  if (base::FeatureList::IsEnabled(features::kBraveCopyCleanLinkByDefault)) {
    auto url_to_copy = GetURLToCopy();
    if (command == ui::TextEditCommand::COPY && url_to_copy.has_value()) {
      CopySanitizedURL(url_to_copy.value());
      return;
    }
  }
  OmniboxViewViews::ExecuteTextEditCommand(command);
}
#endif  // BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC)

void BraveOmniboxViewViews::ExecuteCommand(int command_id, int event_flags) {
  // Do paste and search here instead of delegating to
  // OmniboxEditModel::PasteAndGo(). In OmniboxEditModel, only normal
  // profile's search provider is used because same AutocompleteClassifier is
  // shared between normal and private profile.
  // Also, early return if |location_bar_view_| is null as it would be needed to
  // get Browser instance pointer. It could be null in unit test.
  if (command_id != IDC_PASTE_AND_GO || !location_bar_view_) {
    return OmniboxViewViews::ExecuteCommand(command_id, event_flags);
  }

  GetClipboardTextForPasteAndSearch(base::BindOnce(
      &BraveOmniboxViewViews::OnClipboardTextForPasteAndSearchRetrieved,
      weak_factory_.GetWeakPtr(), command_id, event_flags));
}

void BraveOmniboxViewViews::OnClipboardTextForPasteAndSearchRetrieved(
    int command_id,
    int event_flags,
    std::u16string clipboard_text) {
  DCHECK(location_bar_view_);

  if (clipboard_text.empty()) {
    OmniboxViewViews::ExecuteCommand(command_id, event_flags);
    return;
  }

  constexpr size_t kMaxSelectionTextLength = 50;
  std::u16string selection_text = gfx::TruncateString(
      clipboard_text, kMaxSelectionTextLength, gfx::WORD_BREAK);

  const auto* service = controller()->client()->GetTemplateURLService();
  const auto url =
      service->GenerateSearchURLForDefaultSearchProvider(selection_text);
  if (!url.is_valid()) {
    OmniboxViewViews::ExecuteCommand(command_id, event_flags);
    return;
  }

  NavigateParams params(location_bar_view_->browser(), url,
                        ui::PAGE_TRANSITION_GENERATED);
  params.disposition = ui::mojom::WindowOpenDisposition::kCurrentTab;
  Navigate(&params);
}

void BraveOmniboxViewViews::GetClipboardTextForPasteAndSearch(
    base::OnceCallback<void(std::u16string)> callback) {
  if (ui::Clipboard::GetForCurrentThread()
          ->IsMarkedByOriginatorAsConfidential()) {
    std::move(callback).Run(std::u16string());
    return;
  }

  GetClipboardText(
      /*notify_if_restricted=*/false,
      base::BindOnce(
          [](base::WeakPtr<BraveOmniboxViewViews> self,
             base::OnceCallback<void(std::u16string)> callback,
             std::u16string clipboard_text) {
            if (self) {
              if (!clipboard_text.empty()) {
                AutocompleteMatch match;
                self->controller()->edit_model()->ClassifyString(
                    clipboard_text, &match, nullptr);
                if (!AutocompleteMatch::IsSearchType(match.type)) {
                  clipboard_text = std::u16string();
                }
              }
              std::move(callback).Run(std::move(clipboard_text));
            }
          },
          weak_factory_.GetWeakPtr(), std::move(callback)));
}

void BraveOmniboxViewViews::UpdateContextMenu(
    ui::SimpleMenuModel* menu_contents) {
  OmniboxViewViews::UpdateContextMenu(menu_contents);
  auto url_to_copy = GetURLToCopy();
  if (url_to_copy.has_value()) {
    BraveUpdateContextMenu(menu_contents, url_to_copy.value());
  }
}

BEGIN_METADATA(BraveOmniboxViewViews)
END_METADATA
