// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QString>

namespace PCManFM {

// File names and paths are attacker-controlled text. Every control character, line break and bidi/format character (U+202A..202E,
// U+2066..2069, U+200E/F, U+061C, ... BMP only; astral tag characters are not handled) becomes U+FFFD, so a name cannot reorder
// or hide the text around it (an "RLO" that makes "gpj.exe" read "exe.jpg"). ZWNJ / ZWJ (U+200C / U+200D) stay: they are legitimate
// (composed emoji, Persian / Indic scripts) and cannot reorder text. One implementation for every surface that shows a name
// (copy dialog, delete / Lixeira confirmations).
QString explorerSafeText(const QString& text);

}  // namespace PCManFM
