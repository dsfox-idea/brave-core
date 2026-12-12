/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/views/location_bar/brave_location_bar_view.h"

#include <optional>
#include <utility>

#include "base/check.h"
#include "base/feature_list.h"
// Growser-gh98
#include "base/functional/bind.h"
#include "base/scoped_multi_source_observation.h"
#include "base/task/bind_post_task.h"
#include "brave/app/vector_icons/vector_icons.h"
#include "brave/browser/themes/brave_theme_service.h"
#include "brave/browser/ui/color/brave_color_id.h"
#include "brave/browser/ui/color/brave_color_mixer.h"  // Growser-gh97
#include "brave/browser/ui/page_info/features.h"
// Growser-gh12
#include "brave/browser/ui/tabs/public/shared_pinned_tab_utils.h"
#include "brave/browser/ui/views/brave_actions/brave_actions_container.h"
#include "brave/browser/ui/views/brave_actions/brave_shields_action_view.h"  // Growser-gh98
#include "brave/browser/ui/views/location_bar/brave_search_conversion/promotion_button_controller.h"
#include "brave/browser/ui/views/location_bar/brave_search_conversion/promotion_button_view.h"
#include "brave/browser/ui/views/location_bar/brave_shields_page_info_controller.h"
#include "brave/browser/ui/views/toolbar/bookmark_button.h"  // Growser-gh98
#include "brave/browser/ui/views/toolbar/brave_toolbar_view.h"
#include "brave/components/commander/common/buildflags/buildflags.h"
#include "brave/components/playlist/core/common/buildflags/buildflags.h"
#include "brave/grit/brave_theme_resources.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/themes/theme_service_factory.h"
// Growser-gh98
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/omnibox/omnibox_theme.h"
// Growser-gh98
#include "chrome/browser/ui/page_action/page_action_properties_provider.h"
#include "chrome/browser/ui/tab_ui_helper.h"
#include "chrome/browser/ui/tabs/features.h"
#include "chrome/browser/ui/views/chrome_layout_provider.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/location_bar/location_icon_view.h"  // Growser-gh98
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
// Growser-gh98
#include "chrome/browser/ui/views/page_action/page_action_container_view.h"
#include "chrome/browser/ui/views/page_action/page_action_view.h"
#include "chrome/grit/branded_strings.h"
#include "components/favicon/content/content_favicon_driver.h"  // Growser-gh98
#include "components/grit/brave_components_strings.h"
// Growser-gh98
#include "components/omnibox/browser/location_bar_model.h"
#include "components/security_state/core/security_state.h"
#include "components/tabs/public/tab_interface.h"
#include "components/vector_icons/vector_icons.h"
#include "components/version_info/channel.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"  // Growser-gh98
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
// Growser-gh98
#include "ui/base/pointer/touch_ui_controller.h"
#include "ui/base/models/image_model.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/image/image.h"  // Growser-gh98
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/views/controls/focus_ring.h"  // Growser-gh97
#include "ui/views/accessibility/view_accessibility.h"  // Growser-gh98
#include "ui/views/controls/highlight_path_generator.h"
// Growser-gh98
#include "ui/views/controls/image_view.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_observer.h"
#include "ui/views/view_utils.h"
#include "url/url_constants.h"

#if BUILDFLAG(ENABLE_PLAYLIST_WEBUI)
#include "brave/browser/ui/tabs/public/brave_tab_features.h"
#include "brave/browser/ui/views/page_action/playlist_page_action_controller.h"
#endif

#if BUILDFLAG(ENABLE_COMMANDER)
#include "brave/browser/ui/commander/commander_service_factory.h"
#include "brave/components/commander/browser/commander_frontend_delegate.h"
#include "brave/components/commander/common/features.h"
#endif

namespace {

constexpr int kOmniboxFaviconSize = 16;  // Growser-gh98

class BraveLocationBarViewFocusRingHighlightPathGenerator
    : public views::HighlightPathGenerator {
 public:
  BraveLocationBarViewFocusRingHighlightPathGenerator() = default;
  BraveLocationBarViewFocusRingHighlightPathGenerator(
      const BraveLocationBarViewFocusRingHighlightPathGenerator&) = delete;
  BraveLocationBarViewFocusRingHighlightPathGenerator& operator=(
      const BraveLocationBarViewFocusRingHighlightPathGenerator&) = delete;

  // HighlightPathGenerator
  SkPath GetHighlightPath(const views::View* view) override {
    return static_cast<const BraveLocationBarView*>(view)
        ->GetFocusRingHighlightPath();
  }
};

std::optional<BraveColorIds> GetFocusRingColor(Profile* profile) {
  if (profile->IsGuestSession()) {
    // Don't update color.
    return std::nullopt;
  }

  return kColorLocationBarFocusRing;
}

}  // namespace

// Growser-gh98
class BraveLocationBarView::BubbleAnchorObserver : public views::ViewObserver {
 public:
  explicit BubbleAnchorObserver(base::RepeatingClosure on_changed)
      : on_changed_(std::move(on_changed)) {}

  void Observe(views::View* anchor) { observations_.AddObservation(anchor); }

 private:
  void OnViewPropertyChanged(views::View* observed_view,
                             const void* key,
                             int64_t old_value) override {
    if (key == views::kAnchoredDialogKey) {
      on_changed_.Run();
    }
  }

  void OnViewIsDeleting(views::View* observed_view) override {
    observations_.RemoveObservation(observed_view);
  }

  base::RepeatingClosure on_changed_;
  base::ScopedMultiSourceObservation<views::View, views::ViewObserver>
      observations_{this};
};

BraveLocationBarView::BraveLocationBarView(BrowserWindowInterface* browser,
                                           Profile* profile,
                                           CommandUpdater* command_updater,
                                           Delegate* delegate,
                                           bool is_popup_mode)
    : LocationBarView(browser,
                      profile,
                      command_updater,
                      delegate,
                      is_popup_mode) {}

BraveLocationBarView::~BraveLocationBarView() = default;

void BraveLocationBarView::Init() {
  // base method calls Update and Layout
  LocationBarView::Init();
  // Change focus ring highlight path
  views::FocusRing* focus_ring = views::FocusRing::Get(this);
  if (focus_ring) {
    focus_ring->SetPathGenerator(
        std::make_unique<
            BraveLocationBarViewFocusRingHighlightPathGenerator>());
    if (const auto color_id = GetFocusRingColor(GetProfile())) {
      focus_ring->SetColorId(color_id.value());
    }
  }

  if (PromotionButtonController::PromotionEnabled(GetProfile()->GetPrefs())) {
    promotion_button_ = AddChildView(std::make_unique<PromotionButtonView>());
    promotion_controller_ = std::make_unique<PromotionButtonController>(
        promotion_button_, omnibox_view_, browser());
  }

  if (page_info::features::IsShowBraveShieldsInPageInfoEnabled()) {
    shields_page_info_controller_ =
        std::make_unique<BraveShieldsPageInfoController>(location_icon_view());
  }

  // brave action buttons
  brave_actions_ = AddChildView(
      std::make_unique<BraveActionsContainer>(browser_, GetProfile()));
  brave_actions_->Init();
  // Growser-gh98
  if (!is_popup_mode_ && browser_ &&
      browser_->GetType() == BrowserWindowInterface::TYPE_NORMAL) {
    site_favicon_ = AddChildView(std::make_unique<views::ImageView>());
    const gfx::Size favicon_size(kOmniboxFaviconSize, kOmniboxFaviconSize);
    site_favicon_->SetImageSize(favicon_size);
    site_favicon_->SetPreferredSize(favicon_size);
    site_favicon_->SetCanProcessEventsWithinSubtree(false);
    site_favicon_->GetViewAccessibility().SetIsIgnored(true);
    site_favicon_->SetVisible(false);
    SetNotifyEnterExitOnChild(true);
    // Let dialogs finish transferring focus before changing their anchors.
    bubble_anchor_observer_ = std::make_unique<BubbleAnchorObserver>(
        base::BindPostTaskToCurrentDefault(base::BindRepeating(
            &BraveLocationBarView::UpdateOptionalControlsVisibility,
            controls_weak_factory_.GetWeakPtr())));
    bubble_anchor_observer_->Observe(location_icon_view());
    if (auto* shields = brave_actions_->GetShieldsActionView()) {
      bubble_anchor_observer_->Observe(shields);
    }
    touch_ui_subscription_ = ui::TouchUiController::Get()->RegisterCallback(
        base::BindRepeating(
            &BraveLocationBarView::UpdateOptionalControlsVisibility,
            base::Unretained(this)));
    UpdateOptionalControlsVisibility();
  }
  // Call Update again to cause a Layout
  Update(nullptr);

  // Stop slide animation for all content settings views icon.
  for (ContentSettingImageView* content_setting_view : content_setting_views_) {
    content_setting_view->disable_animation();
  }
}

#if BUILDFLAG(ENABLE_PLAYLIST_WEBUI)
void BraveLocationBarView::ShowPlaylistBubble(
    playlist::PlaylistBubblesController::BubbleType type) {
  content::WebContents* const contents = GetWebContents();
  if (!contents) {
    return;
  }
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(contents);
  if (!tab) {
    return;
  }
  page_actions::PlaylistPageActionController* const controller =
      tabs::BraveTabFeatures::FromTabFeatures(tab->GetTabFeatures())
          ->playlist_page_action_controller();
  if (!controller) {
    return;
  }
  controller->ShowBubble(type);
}
#endif  // BUILDFLAG(ENABLE_PLAYLIST_WEBUI)

void BraveLocationBarView::Update(content::WebContents* contents) {
  // base Init calls update before our Init is run, so our children
  // may not be initialized yet
  if (brave_actions_) {
    brave_actions_->Update();
  }

  if (shields_page_info_controller_) {
    shields_page_info_controller_->UpdateWebContents(contents);
  }

  UpdateSiteFavicon();  // Growser-gh98
  LocationBarView::Update(contents);
}

// Growser-gh98
BraveBookmarkButton* BraveLocationBarView::AddBookmarkButton(
    std::unique_ptr<BraveBookmarkButton> button) {
  bookmark_button_ = AddChildView(std::move(button));
  return bookmark_button_;
}

void BraveLocationBarView::UpdateSiteFavicon() {
  if (!site_favicon_) {
    return;
  }
  auto* contents = GetWebContents();
  auto* tab = contents ? tabs::TabInterface::MaybeGetFromContents(contents)
                       : nullptr;
  auto* helper = tab ? TabUIHelper::From(tab) : nullptr;
  if (tab != favicon_tab_.get()) {
    favicon_subscription_ = {};
    favicon_tab_ = tab ? tab->GetWeakPtr() : base::WeakPtr<tabs::TabInterface>();
    if (helper) {
      favicon_subscription_ = helper->AddTabUIChangeCallback(
          base::BindRepeating(&BraveLocationBarView::UpdateSiteFavicon,
                              base::Unretained(this)));
    }
  }
  auto* driver = contents
                     ? favicon::ContentFaviconDriver::FromWebContents(contents)
                     : nullptr;
  const gfx::Image image = driver && driver->FaviconIsValid()
                               ? driver->GetFavicon()
                               : gfx::Image();
  site_favicon_->SetImage(
      image.IsEmpty() ? ui::ImageModel::FromVectorIcon(
                            vector_icons::kGlobeIcon, kColorOmniboxActionIcon,
                            kOmniboxFaviconSize)
                      : ui::ImageModel::FromImage(image));
}

views::View* BraveLocationBarView::GetLeadingLocationDecoration(
    bool allow_site_favicon) {
  if (!site_favicon_) {
    return location_icon_view();
  }

  auto* contents = GetWebContents();
  const auto security_level = GetLocationBarModel()->GetSecurityLevel();
  const bool show_site_favicon =
      allow_site_favicon && contents && !IsEditingOrEmpty() &&
      !GetOmniboxController()->IsPopupOpen() &&
      contents->GetLastCommittedURL().SchemeIs(url::kHttpsScheme) &&
      contents->GetVisibleURL() == contents->GetLastCommittedURL() &&
      security_level == security_state::SECURE &&
      !site_favicon_->GetImageModel().IsEmpty();
  if (site_favicon_->GetVisible() != show_site_favicon) {
    site_favicon_->SetVisible(show_site_favicon);
    if (show_site_favicon) {
      location_icon_view()->InsertAfterInFocusList(brave_actions_);
    } else {
      location_icon_view()->InsertBeforeInFocusList(omnibox_view_);
    }
  }
  if (show_site_favicon) {
    location_icon_view()->SetVisible(ShouldShowOptionalControls());
    return site_favicon_;
  }
  return location_icon_view();
}

void BraveLocationBarView::OnOmniboxBlurred() {
#if BUILDFLAG(ENABLE_COMMANDER)
  if (base::FeatureList::IsEnabled(features::kBraveCommander)) {
    if (auto* commander_service =
            commander::CommanderServiceFactory::GetForBrowserContext(
                profile_)) {
      commander_service->Hide();
    }
  }
#endif
  LocationBarView::OnOmniboxBlurred();
}

void BraveLocationBarView::Layout(PassKey) {
  if (ignore_layout_) {
    return;
  }

  LayoutSuperclass<LocationBarView>(this);
}

void BraveLocationBarView::OnVisibleBoundsChanged() {
  if (ignore_layout_) {
    return;
  }

  LocationBarView::OnVisibleBoundsChanged();
}

void BraveLocationBarView::OnChangedImpl(bool suppress_animations) {
  // Growser-gh98
  UpdateOptionalButtons();

  // Invalidates the layout, so it picks up the visibility changes above.
  LocationBarView::OnChangedImpl(suppress_animations);
}

void BraveLocationBarView::OnMouseEntered(const ui::MouseEvent& event) {
  OnOmniboxHovered(true);
  pointer_over_location_bar_ = true;
  UpdateOptionalControlsVisibility();
}

void BraveLocationBarView::OnMouseExited(const ui::MouseEvent& event) {
  LocationBarView::OnMouseExited(event);
  pointer_over_location_bar_ = false;
  UpdateOptionalControlsVisibility();
}

void BraveLocationBarView::OnDidChangeFocus(views::View* before,
                                             views::View* now) {
  LocationBarView::OnDidChangeFocus(before, now);
  if (Contains(before) != Contains(now)) {
    UpdateOptionalControlsVisibility();
  }
}

bool BraveLocationBarView::ShouldShowOptionalControls() const {
  if (!site_favicon_ || pointer_over_location_bar_ ||
      ui::TouchUiController::Get()->touch_ui()) {
    return true;
  }
  const auto* focus_manager = GetFocusManager();
  const auto* shields = brave_actions_->GetShieldsActionView();
  return (focus_manager && Contains(focus_manager->GetFocusedView())) ||
         location_icon_view_->GetProperty(views::kAnchoredDialogKey) ||
         (shields && shields->GetProperty(views::kAnchoredDialogKey));
}

void BraveLocationBarView::UpdateOptionalControlsVisibility() {
  if (!site_favicon_) {
    return;
  }

  if (auto* container = page_action_container()) {
    const bool hide_controls = !ShouldShowOptionalControls();
    // Visibility callbacks can reorder these views within the container.
    const auto action_views = container->children();
    const page_actions::PageActionPropertiesProvider properties;
    for (views::View* child : action_views) {
      auto* action = views::AsViewClass<page_actions::PageActionView>(child);
      if (!action) {
        continue;
      }
      const auto action_id = action->GetActionId();
      // Keep active access and security indicators visible at rest.
      using page_actions::PageActionPriorityCategory;
      const bool always_show =
          action_id == kActionShowFileSystemAccess ||
          properties.GetProperties(action_id).priority ==
              PageActionPriorityCategory::kSecurityTrustAndPermissions;
      action->SetHiddenForOmniboxHover(hide_controls && !always_show);
    }
  }

  UpdateOptionalButtons();
  InvalidateLayout();
}

void BraveLocationBarView::UpdateOptionalButtons() {
  const bool hide_controls = !ShouldShowOptionalControls();
  if (brave_actions_) {
    brave_actions_->SetShouldHide(hide_controls || ShouldHidePageActionIcons());  // Growser-gh98
  }

  if (promotion_controller_) {
    const bool show_button =
        !hide_controls &&  // Growser-gh98
        promotion_controller_->ShouldShowSearchPromotionButton() &&
        !ShouldChipOverrideLocationIcon() && !ShouldShowKeywordBubble();
    promotion_controller_->Show(show_button);
  }
}

std::vector<views::View*> BraveLocationBarView::GetRightMostTrailingViews() {
  std::vector<views::View*> views;
  if (brave_actions_) {
    views.push_back(brave_actions_);
  }
  // Growser-gh98
  if (site_favicon_ && site_favicon_->GetVisible()) {
    views.push_back(location_icon_view());
  }
  if (bookmark_button_) {
    views.push_back(bookmark_button_);
  }
  return views;
}

views::View* BraveLocationBarView::GetSearchPromotionButton() const {
  return promotion_button_;
}

void BraveLocationBarView::RefreshBackground() {
  LocationBarView::RefreshBackground();

  if (shadow_) {
    const bool show_shadow =
        IsMouseHovered() &&
        !GetOmniboxController()->edit_model()->is_caret_visible();
    shadow_->SetVisible(show_shadow);
    return;
  }
}

int BraveLocationBarView::GetMinimumTrailingWidth() const {
  int trailing_width = LocationBarView::GetMinimumTrailingWidth();
  const int elem_pad =
      GetLayoutConstant(LayoutConstant::kLocationBarElementPadding);

  if (brave_actions_ && brave_actions_->GetVisible()) {
    trailing_width += brave_actions_->GetMinimumSize().width() + elem_pad;
  }
  // Growser-gh98
  if (bookmark_button_ && bookmark_button_->GetVisible()) {
    trailing_width += bookmark_button_->GetPreferredSize().width() + elem_pad;
  }
  if (site_favicon_ && site_favicon_->GetVisible() &&
      location_icon_view_->GetVisible()) {
    trailing_width += location_icon_view_->GetPreferredSize().width() + elem_pad;
  }

  return trailing_width;
}

gfx::Size BraveLocationBarView::GetMinimumSize() const {
  gfx::Size min_size = LocationBarView::GetMinimumSize();
  if (!IsInitialized()) {
    return min_size;
  }

  // Skip the additive formula for non-normal browser windows (popups, apps).
  //
  // The additive minimum-width formula produces a larger minimum width than
  // upstream's max(omnibox, leading+trailing) formula. For popup windows opened
  // via JavaScript (e.g. window.open(..., 'width=200')), Chromium's
  // popup-clamping code computes the on-screen position using the *requested*
  // width, then the window is later expanded to meet the minimum. If our
  // minimum exceeds the requested width, the position calculated for the
  // requested width is no longer valid for the actual (larger) window, causing
  // the popup to extend partially outside the work area. Verified by
  // PopupTest.OpenClampedToCurrentDisplay.
  if (browser_->GetType() != BrowserWindowInterface::Type::TYPE_NORMAL) {
    return min_size;
  }

  // Unlike upstream which uses max(omnibox, leading+trailing), reserve space
  // for all children simultaneously so the omnibox always has its minimum
  // alongside all visible decorations.
  const int padding =
      GetLayoutConstant(LayoutConstant::kLocationBarElementPadding);
  const int width = GetInsets().width() + GetMinimumLeadingWidth() + padding +
                    omnibox_view_->GetMinimumSize().width() +
                    GetMinimumTrailingWidth();
  min_size.set_width(width);
  return min_size;
}

void BraveLocationBarView::OnThemeChanged() {
  LocationBarView::OnThemeChanged();

  // Growser-gh97
  if (auto* focus_ring = views::FocusRing::Get(this)) {
    focus_ring->SetHaloThickness(
        HasDarkChromeIconColors(GetColorProvider())
            ? 1.0f
            : views::FocusRing::kDefaultHaloThickness);
  }

  if (!IsInitialized()) {
    return;
  }

  Update(nullptr);
  SetupShadow();
}

void BraveLocationBarView::AddedToWidget() {
  LocationBarView::AddedToWidget();  // Growser-gh98
  SetupShadow();
}

void BraveLocationBarView::ChildVisibilityChanged(views::View* child) {
  LocationBarView::ChildVisibilityChanged(child);
  // Growser-gh98
  // Layout determines the location icon's visibility along with its position.
  if (child == location_icon_view()) {
    return;
  }
  // Normally, PageActionIcons are in a container which is always visible, only
  // the size changes when an icon is shown or hidden. The LocationBarView
  // does not listen to ChildVisibilityChanged events so we must make we Layout
  // and re-caculate trailing decorator positions when a child changes.
  if (std::ranges::contains(GetLeftMostTrailingViews(), child) ||
      std::ranges::contains(GetRightMostTrailingViews(), child)) {
    DeprecatedLayoutImmediately();
    SchedulePaint();
  }
}

void BraveLocationBarView::SetupShadow() {
  const auto* const color_provider = GetColorProvider();
  if (!color_provider) {
    return;
  }

  const int radius = GetBorderRadius();
  ViewShadow::ShadowParameters shadow{
      .offset_x = 0,
      .offset_y = 1,
      .blur_radius = radius,
      .shadow_color = color_provider->GetColor(kColorLocationBarHoveredShadow)};

  shadow_ =
      std::make_unique<ViewShadow>(this, gfx::RoundedCornersF(radius), shadow);
}

int BraveLocationBarView::GetBorderRadius() const {
  return ChromeLayoutProvider::Get()->GetCornerRadiusMetric(
      views::Emphasis::kMaximum, size());
}

void BraveLocationBarView::FocusLocation(bool is_user_initiated,
                                         bool clear_focus_if_failed) {
  // Growser-gh12
  if (brave_tabs::IsSharedPinnedTabEnabled(browser_->GetProfile())) {
    // When updating dummy contents, this could be called even when the widget
    // is inactive. We shouldn't focus the omnibox in that case.
    if (auto* widget = GetWidget(); !widget || !widget->IsActive()) {
      return;
    }
  }

  omnibox_view_->SetFocus(is_user_initiated);
}

SkPath BraveLocationBarView::GetFocusRingHighlightPath() const {
  const SkScalar radius = GetBorderRadius();
  return SkPath::RRect(gfx::RectToSkRect(GetLocalBounds()), radius, radius);
}

ContentSettingImageView*
BraveLocationBarView::GetContentSettingsImageViewForTesting(size_t idx) {
  DCHECK(idx < content_setting_views_.size());
  return content_setting_views_[idx];
}

BEGIN_METADATA(BraveLocationBarView)
END_METADATA
