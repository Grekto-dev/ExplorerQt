// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

namespace PCManFM::Folder11Personal {
QString themePath(); // empty if no usable SVG was found
QString themeName(bool dark);
bool overrides(const QString& name);
// Allowlist validator + reserializer (empty result = rejected; *reason explains, pt-BR). Exposed for tests/tools.
QByteArray validatedSvg(const QByteArray& source, QString* reason = nullptr);
}