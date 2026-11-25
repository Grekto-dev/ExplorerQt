// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QString>
#include <cstdint>

// pt-BR text of the transfer dialog: the formats observed on the Windows 11 copy dialog (VM, 2026-11-25, see docs/fidelity/transfer-dialog.md).
// Pure functions, independent of the process locale (the UI is pt-BR: decimal comma, thousands dot).
namespace ExplorerTransferFormat {

// Size the way the Windows shell prints it: base 1024, units bytes/KB/MB/GB/TB, three significant digits TRUNCATED (not rounded):
// 2684354560 -> "2,50 GB", 100000 -> "97,6 KB", 125829120 -> "120 MB", 0 -> "0 bytes", 1 -> "1 byte".
QString dataSize(std::uint64_t bytes);
// The same figure per second ("420 MB/s", "76,9 KB/s", "1,05 GB/s", "0 bytes/s").
QString speed(double bytesPerSecond);
// "Velocidade: 216 MB/s".
QString speedLabel(double bytesPerSecond);
// Rounded wording of the remaining time, WITHOUT the prefix "Cerca de ": observed "5 segundos", "15 segundos", "1 minuto e 15 segundos",
// "6 minutos", "11 minutos". Below one minute the value is rounded UP to a multiple of 5 s (never 0: the observed text sat at "5 segundos"
// until the end); 60..119 s -> "1 minuto e N segundos"; from 2 min on whole minutes rounded up; from 1 h "1 hora e N minutos" / "N horas"
// (the hour wording was NOT observed on the VM). 0 means "no estimate yet" and gives an empty string.
QString remaining(unsigned int seconds);
// "Cerca de 15 segundos" or "Calculando…" when there is no estimate.
QString remainingLine(unsigned int seconds);
// 4021 -> "4.021" (thousands dot).
QString count(std::uint64_t n);
// "1 item" / "4.021 itens".
QString items(std::uint64_t n);

}  // namespace ExplorerTransferFormat
