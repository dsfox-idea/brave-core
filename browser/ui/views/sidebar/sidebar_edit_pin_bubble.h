// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_VIEWS_SIDEBAR_SIDEBAR_EDIT_PIN_BUBBLE_H_
#define BRAVE_BROWSER_UI_VIEWS_SIDEBAR_SIDEBAR_EDIT_PIN_BUBBLE_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/shell_dialogs/select_file_dialog.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "url/gurl.h"

class SkBitmap;

namespace views {
class ImageButton;
class Label;
class MdTextButton;
class Textfield;
class Widget;
}  // namespace views

class SidebarEditPinBubble : public views::BubbleDialogDelegate,
                             public views::TextfieldController,
                             public ui::SelectFileDialog::Listener {
 public:
  using SaveCallback = base::RepeatingCallback<
      void(const std::u16string&, const GURL&, const std::string&)>;
  using SaveCurrentURLCallback = base::RepeatingCallback<GURL()>;

  // Growser-gh15
  struct ContainerControl {
    std::vector<std::pair<std::string, std::u16string>> containers;
    std::string selected_id;
    base::RepeatingCallback<bool(const std::string&)> select;
  };

  static constexpr int kLabelFieldId = 1;
  static constexpr int kURLFieldId = 2;
  static constexpr int kRemoveButtonId = 3;
  static constexpr int kIconButtonId = 4;
  static constexpr int kResetIconButtonId = 5;
  static constexpr int kContainerSelectorId = 6;  // Growser-gh15
  static constexpr int kSetCurrentURLLinkId = 7;
  static constexpr int kCurrentURLStatusId = 8;

  static views::Widget* Show(views::View* anchor,
                             std::u16string label,
                             const GURL& home,
                             const gfx::ImageSkia& page_icon,
                             const gfx::ImageSkia& current_icon,
                             std::string custom_icon,
                             SaveCallback save,
                             SaveCurrentURLCallback save_current_url,
                             base::OnceClosure remove,
                             std::optional<ContainerControl> container_control);

  static views::Widget* ShowNew(views::View* anchor, SaveCallback add);

  SidebarEditPinBubble(const SidebarEditPinBubble&) = delete;
  SidebarEditPinBubble& operator=(const SidebarEditPinBubble&) = delete;
  ~SidebarEditPinBubble() override;

  views::View* GetInitiallyFocusedView() override;

 private:
  SidebarEditPinBubble(views::View* anchor,
                       std::u16string label,
                       const GURL& home,
                       const gfx::ImageSkia& page_icon,
                       const gfx::ImageSkia& current_icon,
                       std::string custom_icon,
                       SaveCallback save,
                       SaveCurrentURLCallback save_current_url,
                       base::OnceClosure remove,
                       std::optional<ContainerControl> container_control);

  void ContentsChanged(views::Textfield* sender,
                       const std::u16string& new_contents) override;
  void FileSelected(const ui::SelectedFileInfo& file, int index) override;
  void FileSelectionCanceled() override;

  GURL ReadHomeURL() const;
  void Save();
  void SetToCurrentURL(const SaveCurrentURLCallback& save_current_url);
  void Remove();
  void ChooseIcon();
  void ResetIcon();
  void OnIconFileRead(std::optional<std::vector<uint8_t>> bytes);
  void OnIconDecoded(const SkBitmap& bitmap);
  void RefreshIconPreview(const gfx::ImageSkia& icon);
  void UpdateButtonStates();

  const GURL original_home_;
  const gfx::ImageSkia page_icon_;
  std::string custom_icon_;
  SaveCallback save_;
  base::OnceClosure remove_;
  bool reading_icon_ = false;
  scoped_refptr<ui::SelectFileDialog> file_dialog_;
  std::unique_ptr<CloseOnDeactivatePin> chooser_pin_;
  raw_ptr<views::Textfield> label_ = nullptr;
  raw_ptr<views::Textfield> url_ = nullptr;
  raw_ptr<views::Label> current_url_status_ = nullptr;
  raw_ptr<views::ImageButton> icon_ = nullptr;
  raw_ptr<views::MdTextButton> reset_icon_ = nullptr;
  raw_ptr<views::Label> error_ = nullptr;
  base::WeakPtrFactory<SidebarEditPinBubble> icon_weak_factory_{this};
};

#endif  // BRAVE_BROWSER_UI_VIEWS_SIDEBAR_SIDEBAR_EDIT_PIN_BUBBLE_H_
