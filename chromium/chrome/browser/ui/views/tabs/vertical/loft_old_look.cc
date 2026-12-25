// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_old_look.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/function_ref.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/contents_web_view.h"
#include "chrome/browser/ui/views/frame/custom_corners_background.h"
#include "chrome/browser/ui/views/frame/multi_contents_background_view.h"
#include "chrome/browser/ui/views/frame/multi_contents_view.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "content/public/browser/web_contents.h"
#include "ui/aura/window.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_tree_owner.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"
#include "ui/views/window/frame_view.h"
#include "ui/views/window/non_client_view.h"
#include "ui/wm/core/window_util.h"

namespace loft {

namespace {

// Whether `view` paints the backdrop to a layer of its own.
bool HasBackdropLayer(const views::View* view) {
  return view->layer() &&
         (views::IsViewClass<MultiContentsBackgroundView>(view) ||
          (view->background() &&
           view->background()->AsA<CustomCornersBackground>()));
}

// Returns a copy of `layer` and everything in it, for a ui::LayerTreeOwner. It
// keeps showing the same when the originals change.
std::unique_ptr<ui::Layer> CloneLayers(const ui::Layer* layer) {
  std::unique_ptr<ui::Layer> clone = layer->Clone();
  for (const ui::Layer* child : layer->children()) {
    clone->Add(CloneLayers(child).release());
  }
  return clone;
}

// Calls `callback` for `view` and everything in it.
void ForEachView(views::View* view,
                 base::FunctionRef<void(views::View*)> callback) {
  callback(view);
  for (views::View* child : view->children()) {
    ForEachView(child, callback);
  }
}

ContentsWebView* GetPane(BrowserView* browser_view) {
  return browser_view->multi_contents_view()->GetActiveContentsView();
}

}  // namespace

void RepaintBackdrops(views::Widget* window) {
  ForEachView(window->GetRootView(), [](views::View* view) {
    if (HasBackdropLayer(view) || !view->parent()) {
      view->SchedulePaint();
    }
  });
}

OldLook::OldLook(BrowserView* browser_view,
                 views::View* sidebar,
                 views::Widget* popover,
                 const std::optional<Backdrop>& backdrop,
                 SkColor ink,
                 std::unique_ptr<OldLook> older)
    : backdrop_(backdrop), ink_(ink), older_(std::move(older)) {
  views::Widget* const window = browser_view->GetWidget();
  std::vector<ui::LayerOwner*> owners = {window->GetNativeWindow(), sidebar};
  if (popover) {
    owners.push_back(popover->GetNativeWindow());
  }
  ForEachView(browser_view, [&owners](views::View* view) {
    if (HasBackdropLayer(view) && view->IsDrawn()) {
      owners.push_back(view);
    }
  });

  for (ui::LayerOwner* owner : owners) {
    // Recreating a layer leaves the old one as it was last painted, without its
    // children.
    std::unique_ptr<ui::Layer> layer = owner->RecreateLayer();
    layer->SetBounds(gfx::Rect(layer->size()));
    if (older_) {
      for (const std::unique_ptr<ui::Layer>& child : older_->layers_) {
        if (child->parent() == owner->layer()) {
          layer->Add(child.get());
        }
      }
    }
    owner->layer()->Add(layer.get());
    owner->layer()->StackAtBottom(layer.get());
    layers_.push_back(std::move(layer));
  }

  ForEachView(browser_view->toolbar(),
              [this](views::View* view) { CopyControls(view); });
  // The buttons of the window are next to everything else.
  for (views::View* child :
       window->non_client_view()->frame_view()->children()) {
    if (child != browser_view) {
      ForEachView(child, [this](views::View* view) { CopyControls(view); });
    }
  }
  if (older_) {
    older_->new_controls_.clear();
  }
}

OldLook::~OldLook() {
  FadeControls(1.0f);
}

void OldLook::SetOpacity(float opacity) {
  FadeControls(1.0f - opacity);
  for (const std::unique_ptr<ui::Layer>& layer : layers_) {
    layer->SetOpacity(opacity);
    // Other layers can come and go in the meantime.
    if (layer->parent()) {
      layer->parent()->StackAtBottom(layer.get());
    }
  }
}

void OldLook::FadeControls(float progress) {
  for (NewControl& control : new_controls_) {
    ui::Layer* const layer =
        control.view.view() ? control.view.view()->layer() : nullptr;
    if (!layer) {
      continue;
    }
    if (layer->opacity() != control.opacity) {
      control.own_opacity = layer->opacity();
    }
    control.opacity = control.own_opacity * progress;
    layer->SetOpacity(control.opacity);
  }
}

void OldLook::CopyControls(views::View* view) {
  if (!view->layer() ||
      view->layer()->parent() != view->GetWidget()->GetLayer() ||
      !view->IsDrawn()) {
    return;
  }

  old_controls_.push_back(wm::RecreateLayersWithClosure(
      view, base::BindRepeating([](ui::LayerOwner* owner) {
        return owner->layer()->visible() ? owner->RecreateLayer() : nullptr;
      })));
  layers_.front()->Add(old_controls_.back()->root());
  NewControl& control = new_controls_.emplace_back();
  control.view.SetView(view);
  control.own_opacity = control.opacity = view->layer()->opacity();
  if (older_) {
    // It can still be fading in.
    const auto older = std::ranges::find_if(
        older_->new_controls_,
        [view](NewControl& older) { return older.view.view() == view; });
    if (older != older_->new_controls_.end() &&
        older->opacity == control.opacity) {
      control.own_opacity = older->own_opacity;
    }
  }
}

OldPage::OldPage(BrowserView* browser_view, std::unique_ptr<OldPage> older)
    : browser_view_(browser_view),
      layers_(std::make_unique<ui::LayerTreeOwner>(CloneLayers(
          GetPane(browser_view)->web_contents()->GetNativeView()->layer()))) {
  const ContentsWebView* const pane = GetPane(browser_view);
  ui::Layer* const root = layers_->root();
  root->SetBounds(pane->ConvertRectToWidget(pane->GetLocalBounds()));
  root->SetRoundedCornerRadius(pane->GetBackgroundRadii());
  root->SetIsFastRoundedCorner(true);
  if (older) {
    older->layers_->root()->SetBounds(
        gfx::Rect(older->layers_->root()->size()));
    root->Add(older->layers_->release());
  }
  browser_view->GetWidget()->GetLayer()->Add(root);
}

OldPage::~OldPage() = default;

void OldPage::SetOpacity(float opacity) {
  layers_->root()->SetOpacity(opacity);
  // Other layers can come and go in the meantime.
  layers_->root()->parent()->StackAbove(layers_->root(),
                                        GetPane(browser_view_)->layer());
}

}  // namespace loft
