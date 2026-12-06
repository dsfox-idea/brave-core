/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/views/sidebar/sidebar_pinned_tab_view.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "brave/browser/ui/views/sidebar/sidebar_button_view.h"
#include "cc/paint/paint_flags.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/layout_provider.h"
#include "ui/views/style/typography.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace {

// The tab strip's badge, at its numbers: a 16px disc carrying a 12px container
// icon (BraveTab::SmallAccentIconView).
constexpr int kBadgeSize = 16;
constexpr int kBadgeIconSize = 12;

// The accent outline. The tab strip strokes the tab's own rounded-rectangle
// shape, so the entry gets a rounded rectangle too rather than a circle - a
// ring reads as a different thing standing next to the strip.
constexpr float kOutlineStrokeWidth = 1.0f;
constexpr float kOutlineCornerRadius = 8.0f;

}  // namespace

// Everything accent-coloured lives here, on its own layer, and that is the
// point: ConfigureInkDrop puts the button's ink drop in LayerRegion::kAbove, so
// anything painted onto the button's canvas ends up *under* the hover and
// activation highlight - which is what made the badge look like it was behind
// the favicon and washed the entry out after a hover. The tab strip has the
// same problem and answers it the same way: BraveTab::SmallAccentIconView is a
// child that paints to a layer.
class SidebarPinnedTabView::AccentOverlayView : public views::View {
  METADATA_HEADER(AccentOverlayView, views::View)

 public:
  AccentOverlayView() {
    SetCanProcessEventsWithinSubtree(false);
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    SetVisible(false);
  }

  AccentOverlayView(const AccentOverlayView&) = delete;
  AccentOverlayView& operator=(const AccentOverlayView&) = delete;
  ~AccentOverlayView() override = default;

  void SetAccent(std::optional<TabAccentColors> colors, ui::ImageModel icon) {
    colors_ = colors;
    icon_ = std::move(icon);
    SetVisible(colors_.has_value());
    SchedulePaint();
  }

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    if (!colors_.has_value()) {
      return;
    }

    gfx::RectF bounds(GetLocalBounds());
    bounds.Inset(kOutlineStrokeWidth / 2);

    cc::PaintFlags outline_flags;
    outline_flags.setAntiAlias(true);
    outline_flags.setStyle(cc::PaintFlags::kStroke_Style);
    outline_flags.setStrokeWidth(kOutlineStrokeWidth);
    outline_flags.setColor(colors_->border_color);
    canvas->DrawRoundRect(bounds, kOutlineCornerRadius, outline_flags);

    if (icon_.IsEmpty()) {
      return;
    }

    // Bottom-left, where BraveTab puts the small accent icon.
    const gfx::Point center(GetLocalBounds().x() + kBadgeSize / 2,
                            GetLocalBounds().bottom() - kBadgeSize / 2);

    cc::PaintFlags badge_flags;
    badge_flags.setAntiAlias(true);
    badge_flags.setStyle(cc::PaintFlags::kFill_Style);
    badge_flags.setColor(colors_->background_color);
    canvas->DrawCircle(center, kBadgeSize / 2, badge_flags);

    badge_flags.setStyle(cc::PaintFlags::kStroke_Style);
    badge_flags.setStrokeWidth(1);
    badge_flags.setColor(colors_->icon_border_color);
    canvas->DrawCircle(center, kBadgeSize / 2 - 0.5f, badge_flags);

    const gfx::ImageSkia image = icon_.Rasterize(GetColorProvider());
    canvas->DrawImageInt(image, 0, 0, image.width(), image.height(),
                         center.x() - kBadgeIconSize / 2,
                         center.y() - kBadgeIconSize / 2, kBadgeIconSize,
                         kBadgeIconSize, true);
  }

 private:
  std::optional<TabAccentColors> colors_;
  ui::ImageModel icon_;
};

BEGIN_METADATA(SidebarPinnedTabView, AccentOverlayView)
END_METADATA

SidebarPinnedTabView::SidebarPinnedTabView(
    base::RepeatingCallback<std::u16string()> get_shortcut_text)
    : SidebarItemView(u""), get_shortcut_text_(std::move(get_shortcut_text)) {
  accent_overlay_ = AddChildView(std::make_unique<AccentOverlayView>());
}

SidebarPinnedTabView::~SidebarPinnedTabView() = default;

void SidebarPinnedTabView::SetContainerAccent(
    std::optional<TabAccentColors> colors,
    ui::ImageModel icon) {
  accent_colors_ = colors;
  has_accent_icon_ = !icon.IsEmpty();
  accent_overlay_->SetAccent(colors, std::move(icon));
}

bool SidebarPinnedTabView::IsAccentOnItsOwnLayer() const {
  return accent_overlay_->layer() != nullptr;
}

void SidebarPinnedTabView::SetActiveTab(bool active) {
  SetActiveState(active);

  if (is_active_tab_ == active) {
    return;
  }
  is_active_tab_ = active;
  SchedulePaint();
}

views::View* SidebarPinnedTabView::GetAccentOverlayForTesting() {
  return accent_overlay_;
}

void SidebarPinnedTabView::Layout(PassKey key) {
  LayoutSuperclass<SidebarItemView>(this);

  // Over the favicon, inside the button's own margins.
  accent_overlay_->SetBoundsRect(GetContentsBounds());
}

// Growser-165: everything below only forwards. The block decides what the
// gesture is; this class just makes sure the button half of the entry stops
// pretending a completed drag was a click.
bool SidebarPinnedTabView::OnMousePressed(const ui::MouseEvent& event) {
  HideHoverPopup();
  if (drag_delegate_) {
    drag_delegate_->OnEntryMousePressed(this, event);
  }
  return SidebarItemView::OnMousePressed(event);
}

bool SidebarPinnedTabView::OnMouseDragged(const ui::MouseEvent& event) {
  if (drag_delegate_ && drag_delegate_->OnEntryMouseDragged(this, event)) {
    dragging_ = true;
    return true;
  }
  return SidebarItemView::OnMouseDragged(event);
}

void SidebarPinnedTabView::OnMouseReleased(const ui::MouseEvent& event) {
  if (drag_delegate_) {
    drag_delegate_->OnEntryMouseReleased(this, event);
  }

  // The superclass consults IsTriggerableEvent(), which is false while
  // `dragging_` - so this settles the button's state without firing a click.
  SidebarItemView::OnMouseReleased(event);
  dragging_ = false;
}

void SidebarPinnedTabView::OnMouseCaptureLost() {
  if (drag_delegate_) {
    drag_delegate_->OnEntryDragCancelled(this);
  }
  dragging_ = false;
  SidebarItemView::OnMouseCaptureLost();
}

bool SidebarPinnedTabView::IsTriggerableEvent(const ui::Event& e) {
  return !dragging_ && SidebarItemView::IsTriggerableEvent(e);
}

void SidebarPinnedTabView::StateChanged(ButtonState old_state) {
  SidebarItemView::StateChanged(old_state);
  if (GetState() == STATE_HOVERED) {
    hover_timer_.Start(FROM_HERE, base::Milliseconds(500), this,
                       &SidebarPinnedTabView::ShowHoverPopup);
  } else {
    HideHoverPopup();
  }
}

void SidebarPinnedTabView::ShowHoverPopup() {
  if (hover_popup_ || !IsDrawn() || !GetWidget()->IsActive()) {
    return;
  }

  auto contents = std::make_unique<views::View>();
  contents->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical));
  auto* title = contents->AddChildView(
      std::make_unique<views::Label>(GetViewAccessibility().GetCachedName()));
  title->SetMaximumWidthSingleLine(280);
  title->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);

  const std::u16string shortcut = get_shortcut_text_.Run();
  if (!shortcut.empty()) {
    auto* label = contents->AddChildView(std::make_unique<views::Label>(
        shortcut, views::style::CONTEXT_LABEL, views::style::STYLE_SECONDARY));
    label->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
  }

  hover_popup_delegate_ = std::make_unique<views::BubbleDialogDelegate>(
      this, views::BubbleBorder::BOTTOM_LEFT);
  hover_popup_delegate_->SetContentsView(std::move(contents));
  hover_popup_delegate_->SetButtons(
      static_cast<int>(ui::mojom::DialogButton::kNone));
  hover_popup_delegate_->SetAccessibleWindowRole(ax::mojom::Role::kTooltip);
  hover_popup_delegate_->SetCanActivate(false);
  hover_popup_delegate_->set_accept_events(false);
  hover_popup_delegate_->set_focus_traversable_from_anchor_view(false);
  hover_popup_delegate_->set_highlight_button_when_shown(false);
  hover_popup_delegate_->set_margins(
      views::LayoutProvider::Get()->GetInsetsMetric(
          views::INSETS_TOOLTIP_BUBBLE));
  hover_popup_ = views::BubbleDialogDelegate::CreateBubble(
      hover_popup_delegate_.get(),
      base::BindOnce(
          [](SidebarPinnedTabView* entry, views::Widget::ClosedReason) {
            // A close can originate in the delegate. Keep both objects alive
            // until that call returns and destroy the widget first.
            auto runner = base::SequencedTaskRunner::GetCurrentDefault();
            runner->DeleteSoon(FROM_HERE, std::move(entry->hover_popup_));
            runner->DeleteSoon(FROM_HERE,
                               std::move(entry->hover_popup_delegate_));
          },
          base::Unretained(this)));
  hover_popup_->SetVisibilityChangedAnimationsEnabled(false);
  hover_popup_->ShowInactive();
}

void SidebarPinnedTabView::HideHoverPopup() {
  hover_timer_.Stop();
  hover_popup_.reset();
  hover_popup_delegate_.reset();
}

BEGIN_METADATA(SidebarPinnedTabView)
END_METADATA
