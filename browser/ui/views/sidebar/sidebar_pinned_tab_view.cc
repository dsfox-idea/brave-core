/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/views/sidebar/sidebar_pinned_tab_view.h"

#include <algorithm>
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
#include "ui/gfx/geometry/insets.h"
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

// Leave room between the favicon and its one-DIP Container outline.
constexpr int kOutlineIconPadding = 2;
constexpr float kOutlineStrokeWidth = 1.0f;
constexpr float kOutlineCornerRadius = 5.0f;
constexpr int kHoverPopupMaxWidth = 280;
constexpr int kHoverPopupShortcutSpacing = 12;

}  // namespace

// Paint the outline above the button's hover and activation highlight.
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

  void SetColor(std::optional<SkColor> color) {
    color_ = color;
    SetVisible(color_.has_value());
    SchedulePaint();
  }

  std::optional<SkColor> color() const { return color_; }

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    if (!color_.has_value()) {
      return;
    }

    gfx::RectF bounds(GetLocalBounds());
    bounds.Inset(kOutlineStrokeWidth / 2);

    cc::PaintFlags outline_flags;
    outline_flags.setAntiAlias(true);
    outline_flags.setStyle(cc::PaintFlags::kStroke_Style);
    outline_flags.setStrokeWidth(kOutlineStrokeWidth);
    outline_flags.setColor(*color_);
    canvas->DrawRoundRect(bounds, kOutlineCornerRadius, outline_flags);
  }

 private:
  std::optional<SkColor> color_;
};

BEGIN_METADATA(SidebarPinnedTabView, AccentOverlayView)
END_METADATA

SidebarPinnedTabView::SidebarPinnedTabView(
    base::RepeatingCallback<std::u16string()> get_shortcut_text)
    : SidebarItemView(u""), get_shortcut_text_(std::move(get_shortcut_text)) {
  accent_overlay_ = AddChildView(std::make_unique<AccentOverlayView>());
}

SidebarPinnedTabView::~SidebarPinnedTabView() = default;

void SidebarPinnedTabView::SetContainerBorderColor(
    std::optional<SkColor> color) {
  accent_overlay_->SetColor(color);
}

std::optional<SkColor> SidebarPinnedTabView::container_border_color() const {
  return accent_overlay_->color();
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

  // Growser-gh15: follow the favicon's position, independent of the tile size.
  const gfx::Rect& icon = image_container_view()->bounds();
  if (icon.IsEmpty()) {
    accent_overlay_->SetBoundsRect({});
    return;
  }
  const int side = std::min({std::max(icon.width(), icon.height()) +
                                 2 * kOutlineIconPadding,
                             width(), height()});
  const gfx::Point center = icon.CenterPoint();
  gfx::Rect outline(center.x() - side / 2, center.y() - side / 2, side, side);
  outline.AdjustToFit(GetLocalBounds());
  accent_overlay_->SetBoundsRect(outline);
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
  auto* layout = contents->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kHorizontal, gfx::Insets(),
      kHoverPopupShortcutSpacing));
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);
  auto* title = contents->AddChildView(
      std::make_unique<views::Label>(GetViewAccessibility().GetCachedName()));
  title->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
  layout->SetFlexForView(title, 1);

  int max_title_width = kHoverPopupMaxWidth;
  if (const auto shortcut = get_shortcut_text_.Run(); !shortcut.empty()) {
    auto* label = contents->AddChildView(std::make_unique<views::Label>(
        shortcut, views::style::CONTEXT_LABEL, views::style::STYLE_SECONDARY));
    max_title_width -=
        label->GetPreferredSize().width() + kHoverPopupShortcutSpacing;
  }
  title->SetMaximumWidthSingleLine(std::max(1, max_title_width));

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
