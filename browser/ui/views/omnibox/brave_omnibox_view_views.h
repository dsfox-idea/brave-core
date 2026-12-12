/* Copyright (c) 2023 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_UI_VIEWS_OMNIBOX_BRAVE_OMNIBOX_VIEW_VIEWS_H_
#define BRAVE_BROWSER_UI_VIEWS_OMNIBOX_BRAVE_OMNIBOX_VIEW_VIEWS_H_

#include <optional>

#include "base/functional/callback_forward.h"
#include "base/gtest_prod_util.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "ui/base/metadata/metadata_header_macros.h"

class GURL;

class BraveOmniboxViewViews : public OmniboxViewViews {
  METADATA_HEADER(BraveOmniboxViewViews, OmniboxViewViews)

 public:
  BraveOmniboxViewViews(bool popup_window_mode,
                        OmniboxController* controller,
                        LocationBarView* location_bar_view,
                        const gfx::FontList& font_list);

  BraveOmniboxViewViews(const BraveOmniboxViewViews&) = delete;
  BraveOmniboxViewViews& operator=(const BraveOmniboxViewViews&) = delete;
  ~BraveOmniboxViewViews() override;

  bool SelectedTextIsURL();
  void CleanAndCopySelectedURL();

 protected:
  std::optional<GURL> GetURLToCopy();
  void CopySanitizedURL(const GURL& url);
#if BUILDFLAG(IS_WIN)
  // View overrides:
  bool AcceleratorPressed(const ui::Accelerator& accelerator) override;
#endif  // BUILDFLAG(IS_WIN)
  bool GetAcceleratorForCommandId(int command_id,
                                  ui::Accelerator* accelerator) const override;

  // Growser-gh78: only the painted address changes in its resting state.
  void OnPaint(gfx::Canvas* canvas) override;
  void OnMouseEntered(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;
  void OnFocus() override;
  void OnBlur() override;

  // ui::views::Textfield
#if BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_MAC)
  void ExecuteTextEditCommand(ui::TextEditCommand command) override;
#endif
  void ExecuteCommand(int command_id, int event_flags) override;

  // ui::views::TextfieldController:
  void UpdateContextMenu(ui::SimpleMenuModel* menu_contents) override;

 private:
  bool PaintRestingNtpPlaceholder(gfx::Canvas* canvas);
  bool ShouldShowPlaceholderText() const override;
  void SetEmphasis(bool emphasize, const gfx::Range& range) override;
  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& event) override;

  FRIEND_TEST_ALL_PREFIXES(BraveOmniboxViewViewsTest, PasteAndSearchTest);
  FRIEND_TEST_ALL_PREFIXES(BraveOmniboxViewViewsTest,
                           RestingAddressShowsHostAndTitle);
  FRIEND_TEST_ALL_PREFIXES(BraveOmniboxViewViewsTest,
                           RestingAddressHidesTitleWhileLoading);
  FRIEND_TEST_ALL_PREFIXES(BraveOmniboxViewViewsTest,
                           RestingAddressMatchesNativeWwwElision);

  struct RestingAddress {
    std::u16string host;
    std::u16string title;
  };
  std::optional<RestingAddress> GetRestingAddress(bool hovered) const;
  bool PaintRestingAddress(gfx::Canvas* canvas, const RestingAddress& address);

  const raw_ptr<LocationBarView> location_bar_;  // Growser-gh78

  void GetClipboardTextForPasteAndSearch(
      base::OnceCallback<void(std::u16string)> callback);
  void OnClipboardTextForPasteAndSearchRetrieved(int command_id,
                                                 int event_flags,
                                                 std::u16string clipboard_text);

  bool suppress_native_ntp_placeholder_ = false;
  base::WeakPtrFactory<BraveOmniboxViewViews> weak_factory_{this};
};

#endif  // BRAVE_BROWSER_UI_VIEWS_OMNIBOX_BRAVE_OMNIBOX_VIEW_VIEWS_H_
