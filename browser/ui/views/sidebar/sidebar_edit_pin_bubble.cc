// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/views/sidebar/sidebar_edit_pin_bubble.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "base/base64.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "brave/components/containers/buildflags/buildflags.h"  // Growser-gh15
#include "brave/grit/brave_generated_resources.h"
#include "components/strings/grit/components_strings.h"
#include "components/vector_icons/vector_icons.h"
#include "services/data_decoder/public/cpp/decode_image.h"
#include "skia/ext/image_operations.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/base/models/simple_combobox_model.h"  // Growser-gh15
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/ui_base_types.h"
#include "ui/color/color_id.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image_skia_rep.h"
#include "ui/shell_dialogs/select_file_policy.h"
#include "ui/shell_dialogs/selected_file_info.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/combobox/combobox.h"  // Growser-gh15
#include "ui/views/controls/label.h"
#include "ui/views/controls/link.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/style/typography.h"
#include "ui/views/view.h"
#include "ui/views/view_tracker.h"  // Growser-gh15
#include "ui/views/widget/widget.h"

namespace {

constexpr size_t kMaxIconFileSize = 4 * 1024 * 1024;
constexpr size_t kMaxSavedIconSize = 16 * 1024;
constexpr size_t kMaxDecodedIconSize = 16 * 1024 * 1024;
constexpr int kSavedIconSize = 32;
constexpr int kPreviewIconSize = 20;
constexpr int kFieldHeight = 36;

views::BubbleBorder::Arrow ArrowForAnchor(views::View* anchor) {
  return anchor->GetBoundsInScreen().CenterPoint().x() <
                 anchor->GetWidget()
                     ->GetWindowBoundsInScreen()
                     .CenterPoint()
                     .x()
             ? views::BubbleBorder::LEFT_TOP
             : views::BubbleBorder::RIGHT_TOP;
}

views::Label* AddFieldLabel(views::View* parent, int message_id) {
  auto* label = parent->AddChildView(
      std::make_unique<views::Label>(l10n_util::GetStringUTF16(message_id)));
  label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  return label;
}

#if BUILDFLAG(ENABLE_CONTAINERS)
// Growser-gh15
void AddContainerSelector(views::View* form,
                          SidebarEditPinBubble::ContainerControl control) {
  const auto tooltip =
      l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_CONTAINER_TOOLTIP);
  AddFieldLabel(form, IDS_SIDEBAR_EDIT_PIN_CONTAINER)
      ->SetCustomTooltipText(tooltip);
  std::vector<std::string> ids(1);
  std::vector<ui::SimpleComboboxModel::Item> items;
  items.emplace_back(
      l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_NO_PARTITION));
  std::optional<size_t> selected;
  if (control.selected_id.empty()) {
    selected = 0;
  }
  for (auto& [id, label] : control.containers) {
    if (id == control.selected_id) {
      selected = items.size();
    }
    ids.push_back(std::move(id));
    items.emplace_back(std::move(label));
  }

  auto* selector = form->AddChildView(std::make_unique<views::Combobox>(
      std::make_unique<ui::SimpleComboboxModel>(std::move(items))));
  selector->SetID(SidebarEditPinBubble::kContainerSelectorId);
  selector->GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_CONTAINER));
  selector->SetTooltipTextAndAccessibleName(tooltip);
  selector->SetSelectedIndex(selected);
  selector->SetSizeToLargestLabel(false);
  selector->SetCallback(base::BindRepeating(
      [](views::Combobox* selector, const std::vector<std::string>& ids,
         const base::RepeatingCallback<bool(const std::string&)>& select,
         std::optional<size_t>& selected) {
        const auto next = selector->GetSelectedIndex();
        if (!next || next == selected) {
          return;
        }
        views::ViewTracker tracker(selector);
        const bool changed = select.Run(ids[*next]);
        if (!tracker.view()) {
          return;
        }
        if (changed) {
          selected = next;
        } else {
          selector->SetSelectedIndex(selected);
        }
      },
      base::Unretained(selector), std::move(ids), std::move(control.select),
      base::OwnedRef(selected)));
}
#endif

SkBitmap ResizeIcon(const SkBitmap& bitmap, int max_side) {
  const double scale =
      static_cast<double>(max_side) / std::max(bitmap.width(), bitmap.height());
  if (scale >= 1.0) {
    return bitmap;
  }
  return skia::ImageOperations::Resize(
      bitmap, skia::ImageOperations::RESIZE_BEST,
      std::max(1, static_cast<int>(std::lround(scale * bitmap.width()))),
      std::max(1, static_cast<int>(std::lround(scale * bitmap.height()))));
}

}  // namespace

// static
views::Widget* SidebarEditPinBubble::Show(
    views::View* anchor,
    std::u16string label,
    const GURL& home,
    const gfx::ImageSkia& page_icon,
    const gfx::ImageSkia& current_icon,
    std::string custom_icon,
    SaveCallback save,
    SaveCurrentURLCallback save_current_url,
    base::OnceClosure remove,
    std::optional<ContainerControl> container_control) {
  struct BubbleOwner {
    std::unique_ptr<SidebarEditPinBubble> delegate;
    std::unique_ptr<views::Widget> widget;
  };
  auto owner = std::make_unique<BubbleOwner>();
  owner->delegate.reset(new SidebarEditPinBubble(
      anchor, std::move(label), home, page_icon, current_icon,
      std::move(custom_icon), std::move(save), std::move(save_current_url),
      std::move(remove), std::move(container_control)));
  auto* owner_ptr = owner.get();
  owner_ptr->widget = views::BubbleDialogDelegate::CreateBubble(
      owner_ptr->delegate.get(),
      base::BindOnce(
          [](std::unique_ptr<BubbleOwner> owned_bubble,
             views::Widget::ClosedReason) {
            // The widget owns the form views. Drop the delegate's references
            // before destroying it.
            auto& delegate = *owned_bubble->delegate;
            delegate.icon_weak_factory_.InvalidateWeakPtrs();
            if (delegate.file_dialog_) {
              delegate.file_dialog_->ListenerDestroyed();
              delegate.file_dialog_.reset();
            }
            delegate.chooser_pin_.reset();
            delegate.label_ = nullptr;
            delegate.url_ = nullptr;
            delegate.current_url_status_ = nullptr;
            delegate.icon_ = nullptr;
            delegate.reset_icon_ = nullptr;
            delegate.error_ = nullptr;
            // Growser-gh26: Deactivation can close the bubble from inside its
            // widget observer. Keep the widget and delegate alive until that
            // notification returns.
            base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
                FROM_HERE, std::move(owned_bubble));
          },
          std::move(owner)));
  auto* widget = owner_ptr->widget.get();
  widget->Show();
  return widget;
}

// static
views::Widget* SidebarEditPinBubble::ShowNew(views::View* anchor,
                                             SaveCallback add) {
  return Show(anchor, {}, GURL(), gfx::ImageSkia(), gfx::ImageSkia(), {},
              std::move(add), {}, base::OnceClosure(), std::nullopt);
}

SidebarEditPinBubble::SidebarEditPinBubble(
    views::View* anchor,
    std::u16string label,
    const GURL& home,
    const gfx::ImageSkia& page_icon,
    const gfx::ImageSkia& current_icon,
    std::string custom_icon,
    SaveCallback save,
    SaveCurrentURLCallback save_current_url,
    base::OnceClosure remove,
    std::optional<ContainerControl> container_control)
    : BubbleDialogDelegate(anchor, ArrowForAnchor(anchor)),
      original_home_(home),
      page_icon_(page_icon),
      custom_icon_(std::move(custom_icon)),
      save_(std::move(save)),
      remove_(std::move(remove)) {
  set_internal_name("SidebarEditPinBubble");
  SetTitle(remove_ ? IDS_SIDEBAR_EDIT_PIN_TITLE : IDS_SIDEBAR_NEW_PIN_TITLE);
  SetButtons(static_cast<int>(ui::mojom::DialogButton::kOk));
  SetButtonLabel(
      ui::mojom::DialogButton::kOk,
      l10n_util::GetStringUTF16(remove_ ? IDS_SAVE : IDS_SIDEBAR_NEW_PIN_ADD));
  SetButtonStyle(
      ui::mojom::DialogButton::kOk,
      remove_ ? ui::ButtonStyle::kDefault : ui::ButtonStyle::kProminent);
  SetAcceptCallback(
      base::BindOnce(&SidebarEditPinBubble::Save, base::Unretained(this)));

  auto* form = SetContentsView(std::make_unique<views::View>());
  form->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical, gfx::Insets(), 8));

  AddFieldLabel(form, IDS_SIDEBAR_EDIT_PIN_LABEL);
  label_ = form->AddChildView(std::make_unique<views::Textfield>());
  label_->SetID(kLabelFieldId);
  label_->SetDefaultWidthInChars(36);
  label_->SetAccessibleName(
      l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_LABEL));
  label_->SetText(std::move(label));
  label_->SelectAll(false);

  auto* url_heading = form->AddChildView(std::make_unique<views::View>());
  auto* heading_layout =
      url_heading->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 8));
  heading_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);
  heading_layout->SetFlexForView(
      AddFieldLabel(url_heading, IDS_SIDEBAR_EDIT_PIN_URL), 1);
  if (save_current_url) {
    auto* link = url_heading->AddChildView(std::make_unique<views::Link>(
        l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_SET_CURRENT_URL)));
    link->SetID(kSetCurrentURLLinkId);
    link->SetCallback(base::BindRepeating(
        &SidebarEditPinBubble::SetToCurrentURL, base::Unretained(this),
        std::move(save_current_url)));
  }
  auto* url_row = form->AddChildView(std::make_unique<views::View>());
  auto* row_layout =
      url_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 8));
  url_ = url_row->AddChildView(std::make_unique<views::Textfield>());
  url_->SetID(kURLFieldId);
  url_->SetDefaultWidthInChars(22);
  url_->SetMinimumWidthInChars(8);
  url_->SetAccessibleName(l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_URL));
  url_->SetText(base::UTF8ToUTF16(home.spec()));
  url_->SetController(this);
  row_layout->SetFlexForView(url_, 1);

  icon_ = url_row->AddChildView(
      std::make_unique<views::ImageButton>(base::BindRepeating(
          &SidebarEditPinBubble::ChooseIcon, base::Unretained(this))));
  icon_->SetID(kIconButtonId);
  icon_->SetPreferredSize(gfx::Size(kFieldHeight, kFieldHeight));
  icon_->SetImageHorizontalAlignment(views::ImageButton::ALIGN_CENTER);
  icon_->SetImageVerticalAlignment(views::ImageButton::ALIGN_MIDDLE);
  icon_->SetBackground(
      views::CreateRoundedRectBackground(ui::kColorButtonBackground, 8));
  icon_->SetAccessibleName(
      l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_CHOOSE_ICON));
  icon_->SetTooltipText(
      l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_CHOOSE_ICON));

  current_url_status_ = form->AddChildView(std::make_unique<views::Label>(
      std::u16string(), views::style::CONTEXT_LABEL,
      views::style::STYLE_SECONDARY));
  current_url_status_->SetID(kCurrentURLStatusId);
  current_url_status_->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
  current_url_status_->SetVisible(false);

  error_ = form->AddChildView(std::make_unique<views::Label>());
  error_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  error_->SetVisible(false);

  reset_icon_ = form->AddChildView(std::make_unique<views::MdTextButton>(
      base::BindRepeating(&SidebarEditPinBubble::ResetIcon,
                          base::Unretained(this)),
      l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_RESET_ICON)));
  reset_icon_->SetID(kResetIconButtonId);
  reset_icon_->SetVisible(!custom_icon_.empty());

#if BUILDFLAG(ENABLE_CONTAINERS)
  if (container_control) {
    AddContainerSelector(form, std::move(*container_control));
  }
#endif

  if (remove_) {
    auto* split_hint = form->AddChildView(std::make_unique<views::Label>(
        l10n_util::GetStringUTF16(IDS_SIDEBAR_PIN_SPLIT_VIEW_HINT),
        views::style::CONTEXT_LABEL, views::style::STYLE_SECONDARY));
    split_hint->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
    split_hint->SetMultiLine(true);

    auto* remove_button =
        form->AddChildView(std::make_unique<views::MdTextButton>(
            base::BindRepeating(&SidebarEditPinBubble::Remove,
                                base::Unretained(this)),
            l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_REMOVE)));
    remove_button->SetID(kRemoveButtonId);
    remove_button->SetStyle(ui::ButtonStyle::kTonal);
  }

  RefreshIconPreview(current_icon.isNull() ? page_icon_ : current_icon);
  UpdateButtonStates();
}

SidebarEditPinBubble::~SidebarEditPinBubble() {
  if (file_dialog_) {
    file_dialog_->ListenerDestroyed();
  }
}

views::View* SidebarEditPinBubble::GetInitiallyFocusedView() {
  return label_;
}

void SidebarEditPinBubble::ContentsChanged(views::Textfield* sender,
                                           const std::u16string& new_contents) {
  if (sender == url_ && current_url_status_->GetVisible()) {
    current_url_status_->SetVisible(false);
    SizeToContents();
  }
  UpdateButtonStates();
}

GURL SidebarEditPinBubble::ReadHomeURL() const {
  const std::string text =
      base::UTF16ToUTF8(base::TrimWhitespace(url_->GetText(), base::TRIM_ALL));
  GURL parsed(text);
  if (!parsed.has_scheme() && !text.empty() && text.front() != '/' &&
      text.front() != '\\') {
    parsed = GURL("https://" + text);
    if (parsed.has_username() || parsed.has_password()) {
      return GURL();
    }
  }
  if (parsed.is_valid() &&
      (parsed == original_home_ || parsed.SchemeIsHTTPOrHTTPS() ||
       parsed.IsAboutBlank())) {
    return parsed;
  }
  return GURL();
}

void SidebarEditPinBubble::Save() {
  const GURL home = ReadHomeURL();
  if (home.is_valid()) {
    // The edit can update the sidebar entry that anchors this bubble.
    const std::u16string label(label_->GetText());
    const std::string custom_icon = custom_icon_;
    auto save = save_;
    save.Run(label, home, custom_icon);
  }
}

void SidebarEditPinBubble::Remove() {
  // Unpinning rebuilds the sidebar and destroys this bubble's anchor.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE,
                                                           std::move(remove_));
  GetWidget()->Close();
}

void SidebarEditPinBubble::SetToCurrentURL(
    const SaveCurrentURLCallback& save_current_url) {
  const auto widget = GetWidget()->GetWeakPtr();
  const auto save = save_current_url;
  const GURL home = save.Run();
  if (!widget || widget->IsClosed()) {
    return;
  }
  if (home.is_valid()) {
    url_->SetText(base::UTF8ToUTF16(home.spec()));
    UpdateButtonStates();
  }
  const auto status = l10n_util::GetStringUTF16(
      home.is_valid() ? IDS_SIDEBAR_EDIT_PIN_URL_SAVED
                      : IDS_SIDEBAR_EDIT_PIN_CURRENT_URL_UNAVAILABLE);
  current_url_status_->SetText(status);
  current_url_status_->SetVisible(true);
  current_url_status_->GetViewAccessibility().AnnouncePolitely(status);
  SizeToContents();
}

void SidebarEditPinBubble::ChooseIcon() {
  if (file_dialog_ || reading_icon_) {
    return;
  }
  file_dialog_ = ui::SelectFileDialog::Create(this, /*policy=*/nullptr);
  if (!file_dialog_) {
    return;
  }
  // Growser-gh26: Keep the editor open through selection and image decoding.
  chooser_pin_ = PreventCloseOnDeactivate();
  UpdateButtonStates();
  ui::SelectFileDialog::FileTypeInfo types;
  types.extensions = {{FILE_PATH_LITERAL("png"), FILE_PATH_LITERAL("jpg"),
                       FILE_PATH_LITERAL("jpeg"), FILE_PATH_LITERAL("webp"),
                       FILE_PATH_LITERAL("ico"), FILE_PATH_LITERAL("gif"),
                       FILE_PATH_LITERAL("bmp")}};
  file_dialog_->SelectFile(
      ui::SelectFileDialog::SELECT_OPEN_FILE,
      l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_CHOOSE_ICON),
      base::FilePath(), &types, /*file_type_index=*/0,
      base::FilePath::StringType(), GetWidget()->GetNativeWindow());
}

void SidebarEditPinBubble::FileSelected(const ui::SelectedFileInfo& file,
                                        int index) {
  file_dialog_.reset();
  icon_weak_factory_.InvalidateWeakPtrs();
  reading_icon_ = true;
  error_->SetVisible(false);
  UpdateButtonStates();
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&base::ReadFileToBytesWithMaxSize, file.path(),
                     kMaxIconFileSize),
      base::BindOnce(&SidebarEditPinBubble::OnIconFileRead,
                     icon_weak_factory_.GetWeakPtr()));
}

void SidebarEditPinBubble::FileSelectionCanceled() {
  file_dialog_.reset();
  UpdateButtonStates();
  chooser_pin_.reset();
}

void SidebarEditPinBubble::OnIconFileRead(
    std::optional<std::vector<uint8_t>> bytes) {
  if (!bytes) {
    OnIconDecoded(SkBitmap());
    return;
  }
  data_decoder::DecodeImageIsolated(
      *bytes, data_decoder::mojom::ImageCodec::kDefault,
      /*shrink_to_fit=*/true, kMaxDecodedIconSize,
      gfx::Size(kSavedIconSize, kSavedIconSize),
      base::BindOnce(&SidebarEditPinBubble::OnIconDecoded,
                     icon_weak_factory_.GetWeakPtr()));
}

void SidebarEditPinBubble::OnIconDecoded(const SkBitmap& bitmap) {
  reading_icon_ = false;
  std::string encoded;
  SkBitmap resized;
  if (!bitmap.drawsNothing()) {
    resized = ResizeIcon(bitmap, kSavedIconSize);
    if (auto png = gfx::PNGCodec::EncodeBGRASkBitmap(
            resized, /*discard_transparency=*/false)) {
      encoded = base::Base64Encode(*png);
    }
  }
  if (encoded.empty() || encoded.size() > kMaxSavedIconSize) {
    error_->SetText(
        l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_INVALID_ICON));
    error_->SetVisible(true);
  } else {
    custom_icon_ = std::move(encoded);
    RefreshIconPreview(gfx::ImageSkia::CreateFrom1xBitmap(resized));
    reset_icon_->SetVisible(true);
  }
  UpdateButtonStates();
  SizeToContents();
  chooser_pin_.reset();
}

void SidebarEditPinBubble::ResetIcon() {
  icon_weak_factory_.InvalidateWeakPtrs();
  reading_icon_ = false;
  custom_icon_.clear();
  RefreshIconPreview(page_icon_);
  reset_icon_->SetVisible(false);
  error_->SetVisible(false);
  UpdateButtonStates();
  SizeToContents();
}

void SidebarEditPinBubble::RefreshIconPreview(const gfx::ImageSkia& icon) {
  ui::ImageModel preview = ui::ImageModel::FromVectorIcon(
      vector_icons::kGlobeIcon, ui::kColorIcon, kPreviewIconSize);
  if (!icon.isNull()) {
    const SkBitmap preview_bitmap =
        ResizeIcon(icon.GetRepresentation(1.0f).GetBitmap(), kPreviewIconSize);
    if (!preview_bitmap.drawsNothing()) {
      preview = ui::ImageModel::FromImageSkia(
          gfx::ImageSkia::CreateFrom1xBitmap(preview_bitmap));
    }
  }
  icon_->SetImageModel(views::Button::STATE_NORMAL, preview);
}

void SidebarEditPinBubble::UpdateButtonStates() {
  const bool valid_url = ReadHomeURL().is_valid();
  const bool show_invalid_url = !valid_url && !url_->GetText().empty();
  url_->SetInvalid(show_invalid_url);
  url_->GetViewAccessibility().SetDescription(
      show_invalid_url
          ? l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_INVALID_URL)
          : std::u16string());
  const bool importing_icon = file_dialog_ || reading_icon_;
  SetButtonEnabled(ui::mojom::DialogButton::kOk, valid_url && !importing_icon);
  icon_->SetEnabled(!importing_icon);
  reset_icon_->SetEnabled(!importing_icon);
}
