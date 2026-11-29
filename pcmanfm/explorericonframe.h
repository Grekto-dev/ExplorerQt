// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The standard frame of the file / folder / drive icons (docs/fidelity/icon-sizing.md).
//
// The three layers of the Windows theme (the user's downloaded icons, the project's redrawn SVGs, Fluent) and Fluent itself draw their
// pictures with different margins and proportions inside the square canvas, so a .mp4 looked small next to a .pdf. Windows itself fits every
// icon of a category to the same frame (measured in the VM: a document page is 87.5 % of the box high at 32 px and above, a folder 87.5 %
// wide, the margin shrinking to 0 at 16 px). This module does that, at render time, for whatever layer answered: it measures the ink of the
// picture that was rendered (alpha > 16), scales the SOURCE (never a bitmap already at its final size) so that the ink fits the frame of
// its category with the proportions kept, and centres it. Nothing on disk is touched (the downloaded .ico files stay as they are).
#include <QImage>
#include <QRect>
#include <QString>
#include <functional>

namespace PCManFM {
namespace IconFrame {

enum class Category {
    None,     // not framed: command-bar / navigation / window glyphs, emblems, thumbnails, icons the app does not know by role
    Sheet,    // a document page (portrait): the ink height fills the frame
    Folder,   // folders, libraries, archives: the ink width fills the frame
    Device,   // computer, drives, recycle bin, network: the ink fits the frame
    App       // program windows and fonts: Windows draws them wider than the rest
};

// Category of a role or freedesktop alias ("pdf", "application-pdf", "folder", "inode-directory"...); None when it is not framed.
Category categoryOf(const QString& name);
// Off with EXPLORER_ICON_FRAME=0 or setEnabled(false) (measuring the "before" of the table, tests); on by default.
bool enabled();
void setEnabled(bool on);
// Every theme change / re-download drops what was cached (installTheme calls this).
void bumpEpoch();
quint64 epoch();

// The share of the box (0..1) the ink of `category` may fill at `side` device pixels: 1.0 up to 16 px, 0.917 at 24, 0.875 from 32 (Windows).
double frameFraction(Category category, int side);

// Bounding box of the pixels with alpha > threshold; null rect when there are none.
QRect inkRect(const QImage& image, int threshold = 16);

// Renders `render(side)` (a square picture of the role at `side` device pixels, as the layer would paint it) into a `side` x `side` image
// with the ink fitted to the frame of `category` and centred. `render` is called with the box first and, when the ink is not already in the
// frame, with the size that puts it there (the source is re-rendered, not stretched). Returns the picture of the box unchanged when the
// category is None or the frame is off.
QImage normalize(const std::function<QImage(int)>& render, Category category, int side);

}   // namespace IconFrame
}   // namespace PCManFM
