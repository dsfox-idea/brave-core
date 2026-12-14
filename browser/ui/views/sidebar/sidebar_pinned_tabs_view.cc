/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/views/sidebar/sidebar_pinned_tabs_view.h"

#include <algorithm>
#include <memory>
#include <optional>  // Growser-gh15
#include <utility>

#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "brave/browser/ui/color/brave_color_id.h"
#include "brave/browser/ui/sidebar/sidebar_controller.h"
#include "brave/browser/ui/sidebar/sidebar_pinned_tab_data.h"
#include "brave/browser/ui/sidebar/sidebar_pinned_tabs_layout.h"
#include "brave/browser/ui/tabs/brave_tab_prefs.h"
#include "brave/browser/ui/tabs/shared_pinned_tab_service.h"  // Growser-gh15
#include "brave/browser/ui/views/sidebar/sidebar_button_view.h"
#include "brave/browser/ui/views/sidebar/sidebar_container_view.h"
#include "brave/browser/ui/views/sidebar/sidebar_edit_pin_bubble.h"
#include "brave/browser/ui/views/sidebar/sidebar_pinned_tab_view.h"
#include "brave/browser/ui/views/tabs/brave_tab.h"
#include "brave/browser/ui/views/tabs/brave_tab_strip.h"
#include "brave/components/containers/buildflags/buildflags.h"
#include "brave/components/sidebar/browser/pref_names.h"
#include "brave/components/sidebar/browser/sidebar_service.h"
#include "brave/components/static_redirect_helper/static_redirect_helper.h"
#include "brave/components/vector_icons/vector_icons.h"
#include "brave/grit/brave_generated_resources.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/favicon/favicon_service_factory.h"
#include "chrome/browser/image_fetcher/image_fetcher_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_key.h"
#include "chrome/browser/ui/accelerator_table.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/tabs/tab_data.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_user_gesture_details.h"
#include "chrome/browser/ui/view_ids.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/tabs/tab.h"
#include "chrome/browser/ui/views/tabs/tab_strip.h"
#include "components/favicon/content/content_favicon_driver.h"
#include "components/favicon/core/favicon_service.h"
#include "components/image_fetcher/core/image_fetcher.h"
#include "components/image_fetcher/core/image_fetcher_service.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/web_contents.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/base/url_util.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "skia/ext/image_operations.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia_operations.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/view_class_properties.h"
#include "url/url_constants.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

#if BUILDFLAG(ENABLE_CONTAINERS)
#include "brave/browser/containers/containers_service_factory.h"
#include "brave/components/containers/content/browser/storage_partition_utils.h"
#include "brave/components/containers/core/browser/containers_service.h"
#include "brave/components/containers/core/browser/unknown_container.h"
#include "brave/components/containers/core/mojom/containers.mojom.h"
#endif

namespace {

constexpr gfx::Size kIconSize(SidebarButtonView::kExternalIconSize,
                              SidebarButtonView::kExternalIconSize);

constexpr net::NetworkTrafficAnnotationTag kPinnedFaviconTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("growser_sidebar_pinned_favicon", R"(
      semantics {
        sender: "Growser sidebar pinned tabs"
        description: "Requests an icon from Growser's favicon proxy."
        trigger: "A visible pin has no custom or locally available favicon."
        data: "The pinned site's origin and the requested image size."
        destination: OTHER
        destination_other: "Growser's configured favicon redirector."
      }
      policy {
        cookies_allowed: NO
        setting: "Turning off sidebar pins stops these requests."
        policy_exception_justification: "Not implemented."
      })");

constexpr int kEntryHeight = SidebarButtonView::kSidebarButtonSize;
// Growser: pin centers are 38 DIP apart. Keep the regular button margins
// at the top and bottom of the block.
constexpr int kSpacing = 10;
constexpr int kOuterMargins = SidebarButtonView::kMargin * 2;

// Growser-150: the active tab's light. A thin bar, and a glow that is a real
// blur rather than a gradient rectangle - a rectangle has hard top and bottom
// edges and reads as a block, which is what the first attempt looked like.
//
// The glow is blurred from a shape wider than the bar: blurring the 2px bar
// alone spreads far too little mass to see (measured: it peaked at 18% alpha
// and died within 10px, well before reaching the icon). It is not offset
// either - pushing the blur left moves its bright core off the bar, which
// reads as a separate smudge rather than as light coming from the edge.
constexpr int kActiveBarWidth = 2;
constexpr int kActiveGlowSourceWidth = 10;
constexpr int kActiveGlowBlur = 22;
constexpr int kActiveGlowOffset = 0;
constexpr SkAlpha kActiveGlowAlpha = 0xB3;

// Growser-gh15: a shared pin can live in another window while being edited.
tabs::TabInterface* GetSidebarPinForEdit(BrowserWindowInterface* browser,
                                        tabs::TabHandle handle) {
  auto* pin = handle.Get();
  if (!browser || !pin || !pin->IsPinned() ||
      pin->GetBrowserWindowInterface() != browser) {
    return nullptr;
  }
  return tabs::TabInterface::MaybeGetFromContents(
      brave_tabs::ResolveSharedPinnedTab(pin->GetContents()));
}

}  // namespace

SidebarPinnedTabsView::SidebarPinnedTabsView(BrowserWindowInterface* browser)
    : browser_(browser) {
  SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical, gfx::Insets(), kSpacing,
      /*collapse_margins_spacing=*/true));

  auto* prefs = browser_->GetProfile()->GetPrefs();
  auto on_setting_changed = base::BindRepeating(
      &SidebarPinnedTabsView::OnSettingChanged, base::Unretained(this));
  show_pinned_tabs_.Init(sidebar::kSidebarShowPinnedTabs, prefs,
                         on_setting_changed);
  vertical_tabs_enabled_.Init(brave_tabs::kVerticalTabsEnabled, prefs,
                              on_setting_changed);
  sidebar_show_option_.Init(
      sidebar::kSidebarShowOption, prefs,
      base::BindRepeating(&SidebarPinnedTabsView::OnSidebarShowOptionChanged,
                          base::Unretained(this)));

  const auto add_label = l10n_util::GetStringUTF16(IDS_SIDEBAR_NEW_PIN_TITLE);
  add_pin_button_ =
      AddChildView(std::make_unique<SidebarButtonView>(add_label));
  add_pin_button_->SetThemedVectorIcon(kLeoPlusAddIcon);
  add_pin_button_->SetTooltipText(add_label);
  add_pin_button_->SetCallback(base::BindRepeating(
      &SidebarPinnedTabsView::ShowNewPinBubble, base::Unretained(this)));

  browser_->GetTabStripModel()->AddObserver(this);
#if BUILDFLAG(ENABLE_CONTAINERS)
  if (auto* service =
          ContainersServiceFactory::GetForProfile(browser_->GetProfile())) {
    containers_observation_.Observe(service);
  }
#endif
  RebuildEntries();
}

// TabStripModelObserver detaches itself, and by this point the browser may
// already be on its way out - hence nothing here.
SidebarPinnedTabsView::~SidebarPinnedTabsView() = default;

void SidebarPinnedTabsView::Layout(PassKey) {
  const int hosted = HostedCapacity();
  if (IsDrawn() && IsHostingEnabled() && !IsSidebarRetractingOrAutoHidden()) {
    overflow_capacity_ = hosted < static_cast<int>(entries_.size())
                             ? std::optional(hosted)
                             : std::nullopt;
  }

  for (size_t i = 0; i < entries_.size(); ++i) {
    entries_[i]->SetVisible(static_cast<int>(i) < hosted);
  }

  LayoutSuperclass<views::View>(this);

  PublishHostedCount(hosted);
}

int SidebarPinnedTabsView::HostedCapacity() const {
  if (!IsHostingEnabled()) {
    return 0;
  }
  if (IsSidebarRetractingOrAutoHidden()) {
    return AutoHiddenCapacity();
  }
  if (!IsDrawn()) {
    return 0;
  }
  // Keep the add button visible when some pins need to overflow to the strip.
  const int capacity = sidebar::CalculatePinnedTabsCapacity(
      height() - kEntryHeight - kSpacing, kEntryHeight, kSpacing,
      kOuterMargins);
  return std::min(capacity, static_cast<int>(entries_.size()));
}

int SidebarPinnedTabsView::AutoHiddenCapacity() const {
  // Keep the overflow boundary from the last visible layout. If all pins fit,
  // reserve space for newly restored pins until the view can lay them out.
  const int count = static_cast<int>(entries_.size());
  return std::min(overflow_capacity_.value_or(count), count);
}

bool SidebarPinnedTabsView::IsSidebarRetractingOrAutoHidden() const {
  for (const views::View* ancestor = parent(); ancestor;
       ancestor = ancestor->parent()) {
    if (const auto* sidebar =
            views::AsViewClass<SidebarContainerView>(ancestor)) {
      return sidebar->IsSidebarRetractingOrAutoHidden();
    }
  }
  return false;
}

// Growser-150: the light for the tab the user is looking at - a 2px bar at the
// sidebar's right edge, as tall as the entry's icon square, with a real glow
// around it (a Skia shadow, offset to the left so it reaches under the icon).
//
// Painted by the block rather than by the entry, for two reasons: the block
// paints before its children, so the glow lands under the favicons, and it is
// tall enough that the glow fades out on its own instead of being cut off at
// an entry's 32px edge.
void SidebarPinnedTabsView::OnPaintBackground(gfx::Canvas* canvas) {
  views::View::OnPaintBackground(canvas);

  const ui::ColorProvider* color_provider = GetColorProvider();
  if (!color_provider) {
    return;
  }

  for (SidebarPinnedTabView* entry : entries_) {
    if (!entry->GetVisible() || !entry->is_active_tab()) {
      continue;
    }

    // Growser-gh15: the active indicator follows the sidebar theme. The
    // outline around the favicon carries the assigned partition's color.
    const SkColor color = color_provider->GetColor(kColorSidebarButtonPressed);

    // As tall as the icon square the entry draws, not as the favicon inside it.
    gfx::Rect icon = entry->GetContentsBounds();
    icon.Offset(entry->bounds().OffsetFromOrigin());

    // Growser-183: the glow is a dark-theme decoration - see
    // sidebar::ShouldPaintActiveTabGlow, which owns that rule and is tested.
    const bool dark_surface = sidebar::ShouldPaintActiveTabGlow(
        color_provider->GetColor(kColorToolbar));

    // The glow first, blurred out of a wider shape. The source shape itself is
    // not painted - only its shadow is, which is what a glow is.
    if (dark_surface) {
      cc::PaintFlags glow_flags;
      glow_flags.setAntiAlias(true);
      glow_flags.setStyle(cc::PaintFlags::kFill_Style);
      glow_flags.setColor(SK_ColorTRANSPARENT);
      glow_flags.setLooper(gfx::CreateShadowDrawLooper({gfx::ShadowValue(
          gfx::Vector2d(-kActiveGlowOffset, 0), kActiveGlowBlur,
          SkColorSetA(color, kActiveGlowAlpha))}));
      canvas->DrawRoundRect(
          gfx::RectF(width() - kActiveGlowSourceWidth, icon.y(),
                     kActiveGlowSourceWidth, icon.height()),
          kActiveGlowSourceWidth / 2.0f, glow_flags);
    }

    cc::PaintFlags bar_flags;
    bar_flags.setAntiAlias(true);
    bar_flags.setStyle(cc::PaintFlags::kFill_Style);
    bar_flags.setColor(color);
    canvas->DrawRoundRect(gfx::RectF(width() - kActiveBarWidth, icon.y(),
                                     kActiveBarWidth, icon.height()),
                          kActiveBarWidth / 2.0f, bar_flags);
    return;
  }
}

gfx::Size SidebarPinnedTabsView::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  if (!IsHostingEnabled()) {
    return {0, 0};
  }

  // Ask for everything: the layout hands over what it can spare, and Layout()
  // turns that height into the number of entries that fit.
  const int width = kEntryHeight + SidebarButtonView::kMargin * 2;
  const int count = static_cast<int>(entries_.size()) + 1;
  const int height = kOuterMargins + count * kEntryHeight +
                     (count - 1) * kSpacing;
  return {width, height};
}

void SidebarPinnedTabsView::OnThemeChanged() {
  views::View::OnThemeChanged();

  for (size_t i = 0; i < entries_.size(); ++i) {
    UpdateEntry(i);
  }
}

#if BUILDFLAG(ENABLE_CONTAINERS)
void SidebarPinnedTabsView::OnContainersListChanged() {
  if (IsWindowClosing()) {
    return;
  }
  for (size_t i = 0; i < entries_.size(); ++i) {
    UpdateEntry(i);
  }
}
#endif

void SidebarPinnedTabsView::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (IsWindowClosing()) {
    return;
  }

  const size_t pinned_count = static_cast<size_t>(
      browser_->GetTabStripModel()->IndexOfFirstNonPinnedTab());
  if (pinned_count != entries_.size()) {
    RebuildEntries();
    return;
  }

  // Same pinned tabs, but one of them may have been replaced, moved or
  // activated: entry i always mirrors model index i.
  for (size_t i = 0; i < entries_.size(); ++i) {
    UpdateEntry(i);
  }
}

void SidebarPinnedTabsView::OnTabPinnedStateChanged(tabs::TabInterface* tab,
                                                    int index) {
  if (IsWindowClosing()) {
    return;
  }

  RebuildEntries();
}

void SidebarPinnedTabsView::OnTabChangedAt(tabs::TabInterface* tab,
                                           TabChangeType change_type) {
  // Growser-174: the index used to be an argument; Chromium 153 dropped it, so
  // it is looked up. Entry i mirrors model index i, which is what makes that
  // lookup meaningful at all.
  if (!tab) {
    return;
  }
  const int index = browser_->GetTabStripModel()->GetIndexOfTab(tab);
  if (index >= 0 && static_cast<size_t>(index) < entries_.size()) {
    UpdateEntry(static_cast<size_t>(index));
  }
}

bool SidebarPinnedTabsView::IsHostingEnabled() const {
  return sidebar::ShouldHostSidebarPinnedTabs(browser_);
}

// Every tab is on its way out, so there is nothing to mirror. Rebuilding here
// would tear down entry views in the middle of the window's own teardown, and
// a view destroyed while the accessibility layer still holds a reference to it
// leaves a ghost platform node behind.
bool SidebarPinnedTabsView::IsWindowClosing() const {
  return browser_->GetTabStripModel()->closing_all();
}

void SidebarPinnedTabsView::RebuildEntries() {
  // Growser-165: the drag holds a pointer to one of these. A pinned tab
  // appearing or leaving while the pointer is down is rare and not worth
  // following - dropping the gesture is.
  ResetDrag();

  while (!entries_.empty()) {
    auto* entry = entries_.back().get();
    entries_.pop_back();
    RemoveChildViewT(entry);
  }

  // A block that is not hosting keeps no entries at all: fewer views to build,
  // and nothing to destroy when the sidebar or the window goes away.
  const bool hosting_enabled = IsHostingEnabled();
  add_pin_button_->SetVisible(hosting_enabled);
  const int pinned_count =
      hosting_enabled ? browser_->GetTabStripModel()->IndexOfFirstNonPinnedTab()
                      : 0;
  for (int i = 0; i < pinned_count; ++i) {
    auto* entry = AddChildViewAt(
        std::make_unique<SidebarPinnedTabView>(
            base::BindRepeating(&SidebarPinnedTabsView::GetShortcutText,
                                base::Unretained(this), static_cast<size_t>(i))),
        static_cast<size_t>(i));
    entry->set_context_menu_controller(this);
    entry->set_drag_delegate(this);  // Growser-165
    entry->SetCallback(
        base::BindRepeating(&SidebarPinnedTabsView::OnEntryPressed,
                            base::Unretained(this), static_cast<size_t>(i)));
    entries_.push_back(entry);
    UpdateEntry(static_cast<size_t>(i));
  }

  // Closing a pin can change the reserved count while the view is auto-hidden
  // and a layout is not scheduled for it.
  if (!IsDrawn()) {
    PublishHostedCount(HostedCapacity());
  }
  PreferredSizeChanged();
}

void SidebarPinnedTabsView::UpdateEntry(size_t entry_index) {
  CHECK_LT(entry_index, entries_.size());

  auto* model = browser_->GetTabStripModel();
  const int index = static_cast<int>(entry_index);
  auto* window_contents = model->GetWebContentsAt(index);
  auto* contents = brave_tabs::ResolveSharedPinnedTab(window_contents);
  if (!contents) {
    return;
  }

  // Only the owning window writes the pin's metadata to its session.
  if (contents == window_contents) {
    sidebar::RememberPinnedTabHomeURL(browser_, contents);
  }
  SidebarPinnedTabView* entry = entries_[entry_index];

  const auto* label = sidebar::GetPinnedTabLabel(contents);
  std::u16string title = label ? *label : contents->GetTitle();
  if (title.empty()) {
    title = base::UTF8ToUTF16(contents->GetVisibleURL().spec());
  }
  entry->SetAccessibleName(title);

  gfx::ImageSkia icon = sidebar::GetPinnedTabCustomIcon(contents);
  if (icon.isNull()) {
    icon = GetPageIcon(index);
  }
  if (icon.isNull() && index < hosted_count_ && IsDrawn()) {
    if (const auto* home = sidebar::GetPinnedTabHomeURL(contents)) {
      icon = GetFallbackFavicon(*home);
    }
  }
  entry->SetImageModel(
      views::Button::STATE_NORMAL,
      icon.isNull()
          ? ui::ImageModel::FromVectorIcon(vector_icons::kGlobeIcon,
                                           ui::kColorIcon, kIconSize.width())
          : ui::ImageModel::FromImageSkia(
                gfx::ImageSkiaOperations::CreateResizedImage(
                    icon, skia::ImageOperations::RESIZE_BEST, kIconSize)));

  entry->SetActiveTab(model->active_index() == index);

  std::optional<SkColor> border_color;
#if BUILDFLAG(ENABLE_CONTAINERS)
  // Growser-gh15: the sidebar outline identifies the Container in every tab
  // state. Shared pins use the live tab's Container in all windows.
  if (auto* service =
          ContainersServiceFactory::GetForProfile(browser_->GetProfile())) {
    const std::string id = containers::GetContainerIdForWebContents(contents);
    if (!id.empty()) {
      const auto container = service->GetRuntimeContainerById(id);
      border_color = container ? container->background_color
                               : containers::kUnknownContainerBackgroundColor;
    }
  }
#endif
  entry->SetContainerBorderColor(border_color);
}

gfx::ImageSkia SidebarPinnedTabsView::GetPageIcon(int index) const {
  auto* contents = brave_tabs::ResolveSharedPinnedTab(
      browser_->GetTabStripModel()->GetWebContentsAt(index));
  if (!contents) {
    return {};
  }
  auto* driver = favicon::ContentFaviconDriver::FromWebContents(contents);
  const bool has_page_favicon = driver && driver->FaviconIsValid();
  const auto* home = sidebar::GetPinnedTabHomeURL(contents);
  if (contents->WasDiscarded() && home && home->SchemeIsHTTPOrHTTPS() &&
      !has_page_favicon) {
    // A cold pin's tab UI can hold a placeholder from session restoration.
    // Look up the saved site's favicon without waiting for a navigation.
    return {};
  }

  // Read the tab model instead of the tab strip view, whose favicon update can
  // arrive after the sidebar model notification.
  if (auto* tab = tabs::TabInterface::MaybeGetFromContents(contents)) {
    const auto favicon = tabs::TabData::FromTabInterface(tab).favicon;
    // The tab strip represents its generic globe with an image generator.
    if (!favicon.IsEmpty() && !favicon.IsImageGenerator()) {
      return favicon.Rasterize(GetColorProvider());
    }
  }
  if (has_page_favicon) {
    return driver->GetFavicon().AsImageSkia();
  }
  return {};
}

gfx::ImageSkia SidebarPinnedTabsView::GetFallbackFavicon(const GURL& home) {
  auto* profile = browser_->GetProfile();
  if (profile->IsOffTheRecord() || !home.SchemeIsHTTPOrHTTPS() ||
      !home.has_host() || net::IsHostnameNonUnique(home.HostNoBracketsPiece())) {
    return {};
  }

  const std::string domain = home.GetHost();
  const auto [it, inserted] = fallback_favicons_.try_emplace(domain);
  if (!inserted) {
    return it->second;
  }
  if (auto* favicon_service = FaviconServiceFactory::GetForProfile(
          profile, ServiceAccessType::EXPLICIT_ACCESS)) {
    favicon_service->GetFaviconImageForPageURL(
        home,
        base::BindOnce(&SidebarPinnedTabsView::OnLocalFavicon,
                       weak_factory_.GetWeakPtr(), domain),
        &favicon_tasks_);
  } else {
    OnLocalFavicon(domain, {});
  }
  return {};
}

void SidebarPinnedTabsView::OnLocalFavicon(
    std::string domain,
    const favicon_base::FaviconImageResult& result) {
  if (!result.image.IsEmpty()) {
    ApplyFallbackFavicon(domain, result.image);
    return;
  }
  // The sidebar may have been hidden or the pin may have changed while the
  // local lookup was in progress.
  bool needs_favicon = false;
  if (IsDrawn() && !IsWindowClosing()) {
    auto* model = browser_->GetTabStripModel();
    for (int i = 0; i < hosted_count_ && i < model->IndexOfFirstNonPinnedTab();
         ++i) {
      auto* contents =
          brave_tabs::ResolveSharedPinnedTab(model->GetWebContentsAt(i));
      const auto* home = sidebar::GetPinnedTabHomeURL(contents);
      if (home && home->host() == domain &&
          sidebar::GetPinnedTabCustomIcon(contents).isNull() &&
          GetPageIcon(i).isNull()) {
        needs_favicon = true;
        break;
      }
    }
  }
  if (!needs_favicon) {
    fallback_favicons_.erase(domain);
    return;
  }

  FetchProxiedFavicon(domain, domain, /*allow_parent_domain=*/true);
}

void SidebarPinnedTabsView::FetchProxiedFavicon(std::string pin_host,
                                               const std::string& lookup_host,
                                               bool allow_parent_domain) {
  const GURL url = brave::GetProxiedFaviconURL(
      GURL(base::StrCat({url::kHttpsScheme, url::kStandardSchemeSeparator,
                         lookup_host, "/"})));
  auto* service = ImageFetcherServiceFactory::GetForKey(
      browser_->GetProfile()->GetProfileKey());
  if (!service || !url.is_valid()) {
    return;
  }
  service->GetImageFetcher(image_fetcher::ImageFetcherConfig::kDiskCacheOnly)
      ->FetchImage(
          url,
          base::BindOnce(&SidebarPinnedTabsView::OnFetchedFavicon,
                         weak_factory_.GetWeakPtr(), std::move(pin_host),
                         allow_parent_domain),
          image_fetcher::ImageFetcherParams(kPinnedFaviconTrafficAnnotation,
                                            "SidebarFavicon"));
}

void SidebarPinnedTabsView::OnFetchedFavicon(
    std::string domain,
    bool allow_parent_domain,
    const gfx::Image& image,
    const image_fetcher::RequestMetadata& metadata) {
  if (image.IsEmpty() && allow_parent_domain && IsDrawn() &&
      !IsWindowClosing()) {
    const auto parent_domain =
        net::registry_controlled_domains::GetDomainAndRegistry(
            domain, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
    if (!parent_domain.empty() && parent_domain != domain) {
      FetchProxiedFavicon(std::move(domain), parent_domain,
                          /*allow_parent_domain=*/false);
      return;
    }
  }
  ApplyFallbackFavicon(domain, image);
}

void SidebarPinnedTabsView::ApplyFallbackFavicon(const std::string& domain,
                                                  const gfx::Image& image) {
  if (image.IsEmpty()) {
    return;
  }
  fallback_favicons_.at(domain) = image.AsImageSkia();
  for (size_t i = 0; i < static_cast<size_t>(hosted_count_) &&
                     i < entries_.size();
       ++i) {
    UpdateEntry(i);
  }
}

std::u16string SidebarPinnedTabsView::GetShortcutText(
    size_t entry_index) const {
  const int index = static_cast<int>(entry_index);
  auto* model = browser_->GetTabStripModel();
  const int pinned_count = model->IndexOfFirstNonPinnedTab();
  if (index >= pinned_count) {
    return {};
  }

  int command = IDC_SELECT_TAB_0 + index;
  if (command > IDC_SELECT_TAB_7) {
    // The ninth shortcut selects the last tab outside of collapsed groups
    // and within the current focus scope. Pinned tabs are always in scope.
    if (index != pinned_count - 1) {
      return {};
    }
    const auto focused_group = model->GetFocusedGroup();
    for (int i = index + 1; i < model->count(); ++i) {
      const auto group = model->GetTabGroupForTab(i);
      if ((!focused_group || group == focused_group) &&
          (!group || !model->IsGroupCollapsed(*group))) {
        return {};
      }
    }
    command = IDC_SELECT_LAST_TAB;
  }

  ui::Accelerator accelerator;
  return GetAcceleratorForCommandId(command, &accelerator)
             ? accelerator.GetShortcutText()
             : std::u16string();
}

void SidebarPinnedTabsView::OnEntryPressed(size_t entry_index,
                                           const ui::Event& event) {
  auto* model = browser_->GetTabStripModel();
  const int index = static_cast<int>(entry_index);
  if (index >= model->IndexOfFirstNonPinnedTab()) {
    return;
  }

  if (BraveTab::IsSplitViewClick(event) &&
      BraveTab::SplitWithActiveTabOnClick(*model->GetTabAtIndex(index))) {
    return;
  }

  model->ActivateTabAt(index,
                       TabStripUserGestureDetails(
                           TabStripUserGestureDetails::GestureType::kOther));
}

SidebarPinnedTabView* SidebarPinnedTabsView::GetEntryForTesting(
    size_t entry_index) {
  return entry_index < entries_.size() ? entries_[entry_index].get() : nullptr;
}

Tab* SidebarPinnedTabsView::GetTabForEntryForTesting(size_t entry_index) {
  return GetTabForEntry(entry_index);
}

BraveTabStrip* SidebarPinnedTabsView::GetBraveTabStrip() const {
  auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser_);
  if (!browser_view) {
    return nullptr;
  }

  return views::AsViewClass<BraveTabStrip>(
      browser_view->GetViewByID(VIEW_ID_TAB_STRIP));
}

Tab* SidebarPinnedTabsView::GetTabForEntry(size_t entry_index) const {
  if (entry_index >= entries_.size() ||
      static_cast<int>(entry_index) >=
          browser_->GetTabStripModel()->IndexOfFirstNonPinnedTab()) {
    return nullptr;
  }

  auto* tab_strip = GetBraveTabStrip();
  if (!tab_strip) {
    return nullptr;
  }

  // Pinned tabs lead the model, so the entry index is the tab index. The tab is
  // laid out with no width and is not painted while the sidebar hosts it, which
  // the menu does not care about: it works off the model index.
  return tab_strip->tab_at(static_cast<int>(entry_index));
}

void SidebarPinnedTabsView::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType source_type) {
  const auto entry = std::ranges::find(entries_, source);
  if (entry == entries_.end()) {
    return;
  }

  const int index = static_cast<int>(std::distance(entries_.begin(), entry));
  auto* tab = browser_->GetTabStripModel()->GetTabAtIndex(index);
  if (!tab || !tab->IsPinned()) {
    return;
  }
  // Growser-gh15
  auto* contents = brave_tabs::ResolveSharedPinnedTab(tab->GetContents());
  const auto* home = sidebar::GetPinnedTabHomeURL(contents);
  if (!home) {
    return;
  }
  if (IsEditPinBubbleVisible()) {
    pin_bubble_->Close();
  }

  const auto* label = sidebar::GetPinnedTabLabel(contents);
  // Growser-gh26: Reset to the cached favicon if the page has not loaded one.
  gfx::ImageSkia page_icon = GetPageIcon(index);
  if (page_icon.isNull()) {
    const auto cached_icon = fallback_favicons_.find(home->host());
    if (cached_icon != fallback_favicons_.end()) {
      page_icon = cached_icon->second;
    }
  }

  // Growser-gh15
  std::optional<SidebarEditPinBubble::ContainerControl> container_control;
  if (auto selection =
          sidebar::GetPinnedTabContainerSelection(browser_, tab->GetContents())) {
    container_control.emplace(SidebarEditPinBubble::ContainerControl{
        std::move(selection->containers), std::move(selection->selected_id),
        base::BindRepeating(
            [](base::WeakPtr<BrowserWindowInterface> browser,
               tabs::TabHandle handle, const std::string& id) {
              auto* pin = handle.Get();
              return browser && pin && pin->IsPinned() &&
                     pin->GetBrowserWindowInterface() == browser.get() &&
                     sidebar::SetPinnedTabContainer(browser.get(),
                                                    pin->GetContents(), id);
            },
            browser_->GetWeakPtr(), tab->GetHandle())});
  }
  SidebarEditPinBubble::SaveCurrentURLCallback save_current_url;
  const auto& current_url = contents->GetLastCommittedURL();
  if (current_url.is_valid() &&
      (current_url.SchemeIsHTTPOrHTTPS() || current_url.IsAboutBlank())) {
    save_current_url = base::BindRepeating(
        [](base::WeakPtr<BrowserWindowInterface> browser,
           tabs::TabHandle handle) {
          if (auto* pin = GetSidebarPinForEdit(browser.get(), handle)) {
            return sidebar::SetSidebarPinHomeToCurrentURL(pin);
          }
          return GURL();
        },
        browser_->GetWeakPtr(), tab->GetHandle());
  }
  pin_bubble_ =
      SidebarEditPinBubble::Show(
          source, label ? *label : contents->GetTitle(), *home, page_icon,
          sidebar::GetPinnedTabCustomIcon(contents),
          sidebar::GetPinnedTabEncodedIcon(contents),
          base::BindRepeating(
              [](base::WeakPtr<BrowserWindowInterface> browser,
                 tabs::TabHandle handle, const std::u16string& label,
                 const GURL& url, const std::string& icon) {
                if (auto* pin = GetSidebarPinForEdit(browser.get(), handle)) {
                  if (auto* owner = pin->GetBrowserWindowInterface()) {
                    sidebar::EditSidebarPin(owner, pin->GetContents(), label,
                                            url, icon);
                  }
                }
              },
              browser_->GetWeakPtr(), tab->GetHandle()),
          std::move(save_current_url),
          base::BindOnce(
              [](base::WeakPtr<BrowserWindowInterface> browser,
                 tabs::TabHandle handle) {
                if (auto* pin = GetSidebarPinForEdit(browser.get(), handle)) {
                  if (auto* owner = pin->GetBrowserWindowInterface()) {
                    auto* model = owner->GetTabStripModel();
                    model->SetTabPinned(model->GetIndexOfTab(pin), false);
                  }
                }
              },
              browser_->GetWeakPtr(), tab->GetHandle()),
          std::move(container_control))
          ->GetWeakPtr();
}

void SidebarPinnedTabsView::ShowNewPinBubble() {
  if (IsEditPinBubbleVisible()) {
    pin_bubble_->Close();
  }
  pin_bubble_ = SidebarEditPinBubble::ShowNew(
                    add_pin_button_,
                    base::BindRepeating(
                        [](base::WeakPtr<BrowserWindowInterface> browser,
                           const std::u16string& label, const GURL& url,
                           const std::string& icon) {
                          if (browser) {
                            auto* contents = chrome::AddAndReturnTabAt(
                                browser.get(), url, -1, /*foreground=*/true,
                                /*group=*/std::nullopt, /*pinned=*/true);
                            if (contents) {
                              sidebar::EditSidebarPin(browser.get(), contents,
                                                      label, url, icon);
                            }
                          }
                        },
                        browser_->GetWeakPtr()))
                    ->GetWeakPtr();
}

bool SidebarPinnedTabsView::IsEditPinBubbleVisible() const {
  return pin_bubble_ && pin_bubble_->IsVisible();
}

views::Button* SidebarPinnedTabsView::GetAddPinButtonForTesting() {
  return add_pin_button_;
}

void SidebarPinnedTabsView::OnSettingChanged() {
  // The entries themselves follow the setting now, so this both creates and
  // drops them.
  RebuildEntries();

  // Hosting can only be turned off from here, and an invisible or zero-height
  // block is never laid out again - so hand the tabs back right away rather
  // than waiting for a layout that may not come.
  if (!IsHostingEnabled()) {
    PublishHostedCount(0);
  }

  InvalidateLayout();
}

void SidebarPinnedTabsView::VisibilityChanged(views::View* starting_from,
                                              bool is_visible) {
  // Widget visibility notifications can arrive before IsDrawn() changes.
  if (!is_visible && !starting_from && !IsSidebarRetractingOrAutoHidden()) {
    PublishHostedCount(0);
    return;
  }
  // Views can regain visibility without being laid out, e.g. on window
  // restore. Update the strip immediately so pins are only drawn once.
  PublishHostedCount(HostedCapacity());
}

void SidebarPinnedTabsView::OnSidebarShowOptionChanged() {
  if (IsDrawn()) {
    return;
  }
  using ShowSidebarOption = sidebar::SidebarService::ShowSidebarOption;
  const auto option =
      static_cast<ShowSidebarOption>(sidebar_show_option_.GetValue());
  // Switching between Never and hover mode can leave the view hidden.
  if (option == ShowSidebarOption::kShowNever) {
    PublishHostedCount(0);
  } else if (option == ShowSidebarOption::kShowOnMouseOver &&
             IsHostingEnabled()) {
    PublishHostedCount(AutoHiddenCapacity());
  }
}

// Growser-165: the drag inside the sidebar.
//
// Entry i mirrors model index i, so a reorder is nothing but a move in the tab
// strip model - the entries never change places, they redraw with the tab that
// is now at their index. Both indices are inside the pinned range, so the
// model's own ConstrainMoveIndex() has nothing to clamp.
void SidebarPinnedTabsView::OnEntryMousePressed(SidebarPinnedTabView* entry,
                                                const ui::MouseEvent& event) {
  const auto found = std::ranges::find(entries_, entry);
  if (found == entries_.end()) {
    return;
  }

  press_point_ = event.location();
  views::View::ConvertPointToTarget(entry, this, &press_point_);
  drag_context_.set_source(entry);
  drag_context_.set_source_index(
      static_cast<size_t>(std::distance(entries_.begin(), found)));
}

bool SidebarPinnedTabsView::OnEntryMouseDragged(SidebarPinnedTabView* entry,
                                                const ui::MouseEvent& event) {
  if (!drag_context_.source_index() || drag_context_.source() != entry) {
    return false;
  }

  gfx::Point p = event.location();
  views::View::ConvertPointToTarget(entry, this, &p);

  if (!dragging_ && !SidebarItemDragContext::CanStartDrag(press_point_, p)) {
    return false;
  }
  dragging_ = true;

  DrawDragIndicator(CalculateDragIndicatorIndex(p));
  return true;
}

void SidebarPinnedTabsView::OnEntryMouseReleased(SidebarPinnedTabView* entry,
                                                 const ui::MouseEvent& event) {
  if (!dragging_) {
    ResetDrag();
    return;
  }

  if (drag_context_.ShouldMoveItem()) {
    const int from = static_cast<int>(*drag_context_.source_index());
    const int to = static_cast<int>(drag_context_.GetTargetIndex());
    browser_->GetTabStripModel()->MoveWebContentsAt(
        from, to,
        /*select_after_move=*/false);
  }

  ResetDrag();
}

void SidebarPinnedTabsView::OnEntryDragCancelled(SidebarPinnedTabView* entry) {
  ResetDrag();
}

std::optional<size_t> SidebarPinnedTabsView::CalculateDragIndicatorIndex(
    const gfx::Point& p) const {
  if (hosted_count_ <= 0) {
    return std::nullopt;
  }

  // The block reaches exactly as far as the entries it is showing, and no
  // further: the rest of its height is room it asked for, and below it are
  // Brave's own sidebar buttons, which take no part in this. A pointer outside
  // that has no gap to fall into, so nothing is drawn and nothing moves.
  gfx::Rect region = entries_.front()->bounds();
  region.Union(entries_[static_cast<size_t>(hosted_count_) - 1]->bounds());
  region.Outset(SidebarButtonView::kMargin);
  if (!region.Contains(p)) {
    return std::nullopt;
  }

  for (int i = 0; i < hosted_count_; ++i) {
    const gfx::Rect bounds = entries_[static_cast<size_t>(i)]->bounds();
    if (p.y() < bounds.CenterPoint().y()) {
      return static_cast<size_t>(i);
    }
  }
  return static_cast<size_t>(hosted_count_);
}

void SidebarPinnedTabsView::DrawDragIndicator(std::optional<size_t> index) {
  ClearDragIndicator();
  drag_context_.set_drag_indicator_index(index);

  // Right before or right after the entry being dragged is where it already
  // is, so there is nothing to show.
  const auto source = drag_context_.source_index();
  if (!index || !source || hosted_count_ <= 0 || *source == *index ||
      *source + 1 == *index) {
    return;
  }

  // The gap is drawn as the top border of the entry below it, except past the
  // last entry, where it is that entry's bottom border.
  const bool top = *index != static_cast<size_t>(hosted_count_);
  entries_[top ? *index : *index - 1]->DrawHorizontalBorder(top);
}

void SidebarPinnedTabsView::ClearDragIndicator() {
  for (SidebarPinnedTabView* entry : entries_) {
    entry->ClearHorizontalBorder();
  }
}

void SidebarPinnedTabsView::ResetDrag() {
  ClearDragIndicator();
  drag_context_.Reset();
  dragging_ = false;
}

void SidebarPinnedTabsView::PublishHostedCount(int count) {
  if (hosted_count_ == count) {
    return;
  }
  const int old_count = std::exchange(hosted_count_, count);

  if (auto* controller = sidebar::SidebarController::From(browser_)) {
    controller->SetPinnedTabCountHostedBySidebar(count);
  }
  for (int index = old_count; index < count; ++index) {
    UpdateEntry(static_cast<size_t>(index));
  }
}

BEGIN_METADATA(SidebarPinnedTabsView)
END_METADATA
