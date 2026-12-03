// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QString>
#include <cstdint>

// Text of the transfer dialog (pt-BR source, English in the catalogue): the formats observed on the Windows 11 copy dialog (VM, 2026-11-25, see docs/fidelity/transfer-dialog.md).
// Texts go through the catalogue (context ExplorerTransferFormat). Separators: decimal comma and thousands dot in pt-BR and C (the source language),
// the session language's own otherwise (en-US: "9.00 MB/s", "4,021").
namespace ExplorerTransferFormat {

// Size the way the Windows shell prints it: base 1024, units bytes/KB/MB/GB/TB, three significant digits TRUNCATED (not rounded):
// 2684354560 -> "2,50 GB", 100000 -> "97,6 KB", 125829120 -> "120 MB", 0 -> "0 bytes", 1 -> "1 byte".
QString dataSize(std::uint64_t bytes);
// The same figure per second ("420 MB/s", "76,9 KB/s", "1,05 GB/s", "0 bytes/s").
QString speed(double bytesPerSecond);
// "Velocidade: 216 MB/s".
QString speedLabel(double bytesPerSecond);
// The rate of a delete / recycle operation: "Velocidade: 123 itens/s" (items per second, observed on the VM).
QString itemsSpeedLabel(double itemsPerSecond);
// Wording of the remaining time, WITHOUT the prefix "Cerca de ": the grid of the Windows dialog (5 s steps to 30 s, 45 and "60 segundos",
// 15 s steps to 3 min, 30 s steps to 10 min, whole minutes, then "N horas e M minutos" in 5-minute steps), rounded up; the table of observed
// values is in docs/fidelity/transfer-dialog.md section 2. 0 means "no estimate yet" and gives an empty string.
QString remaining(unsigned int seconds);
// "Cerca de 15 segundos" or "Calculando…" when there is no estimate.
QString remainingLine(unsigned int seconds);
// 4021 -> "4.021" (thousands dot).
QString count(std::uint64_t n);
// "1 item" / "4.021 itens".
QString items(std::uint64_t n);
// Debug 6 (QA2 T1/T3): GLib's own error texts that reach the error page untranslated or badly translated. "Error opening directory '/x/dir': Permissão negada"
// (a GLib text the system catalogue lacks: its English prefix stayed) becomes "Não foi possível abrir a pasta “dir”: Permissão negada"; "Erro ao unir o
// arquivo: ..." (GLib's "Error splicing file", rendered "unir" in pt-BR, without the file) becomes "Não foi possível copiar o arquivo “a.bin”: ...".
// Recognised in English AND in the language GLib is using (its own catalogue is asked for the same text). Any other message is returned unchanged.
// `fileName` is the file being copied when the error came (empty: unknown); it is not sanitised here.
QString glibError(const QString& message, const QString& fileName);

}  // namespace ExplorerTransferFormat
