// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QString>

// File names and paths are attacker-controlled text. Anything that puts one in front of the user (boxes, labels, headings) passes it through
// here, and shows it as PLAIN text (never Qt::AutoText: "<b>x</b>" would be rendered as HTML and, in a label that opens links, "<a href=...>"
// could be clicked).
//
// Every control character, line break and bidi/format character (U+202A..202E, U+2066..2069, U+200E/F, U+061C, ... BMP only; astral tag
// characters are not handled) becomes U+FFFD, so a name cannot reorder or hide the text around them (an "RLO" that makes "gpj.exe" read
// "exe.jpg"). ZWNJ / ZWJ (U+200C / U+200D) stay: they are legitimate (composed emoji, Persian / Indic scripts) and cannot reorder text.
// ONE implementation (explorersafetext.cpp) for every surface that shows a name (copy dialog, delete / Recycle Bin confirmations, rename boxes,
// app chooser, network errors).

namespace PCManFM {

QString explorerSafeText(const QString& text);

// True when a name holds what explorerSafeText would replace (control / format / line and paragraph separators; ZWNJ / ZWJ allowed) or what
// cannot be written in UTF-8 (a surrogate without its pair), looking at whole code points, so astral format characters (tag characters) count
// too. The file dialog REFUSES such a name instead of showing it sanitised. Same rule, same file.
bool explorerHasUnsafeText(const QString& text);

}  // namespace PCManFM

namespace ExplorerSafeText {

// Same function under the name the rename / chooser / network-error code calls.
inline QString safeName(const QString& name) { return PCManFM::explorerSafeText(name); }

}  // namespace ExplorerSafeText
