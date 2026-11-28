// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The progress / report box of the recursive "Somente leitura" of Propriedades (review finding M8, docs/fidelity/properties-attributes-job.md).
// Same classic (light Win32) look as "Confirmar Alterações de Atributo": ExplorerFramedDialog + its own style sheet per object name.
#ifndef PCMANFM_EXPLORERATTRDIALOG_H
#define PCMANFM_EXPLORERATTRDIALOG_H

#include "explorerattrjob.h"

#include <QObject>
#include <QPointer>

class QWidget;

namespace PCManFM {
namespace ExplorerProps {

// Runs `request` on a worker thread behind a box with a progress bar, the count and "Cancelar"; when the worker ends the same box turns into
// the report ("N itens alterados, M falhas", the failures with their reason, and a plain statement that nothing is rolled back when the run
// was canceled or failed). Window-modal over `owner`.
//
// `finished` is emitted on the GUI thread after the user dismissed the report. The owner may be destroyed meanwhile: the worker never touches
// a widget, the box dies with the owner, the worker is then canceled and the report is shown in a window of its own. The object deletes itself.
class AttributeRun : public QObject {
    Q_OBJECT
public:
    static AttributeRun* start(QWidget* owner, const AttrRequest& request);
    // Whether the worker is still running (the report may still be on screen).
    bool running() const;
Q_SIGNALS:
    void finished(PCManFM::ExplorerProps::AttrReport report);

private:
    AttributeRun(const AttrRequest& request, QWidget* owner);
    ~AttributeRun() override;
    void onJobFinished();
    void dismissed();

    AttributeJob* job_ = nullptr;
    QPointer<QWidget> box_;
    bool readOnly_ = true;
    bool reported_ = false;
    bool done_ = false;
    AttrReport report_;
};

}   // namespace ExplorerProps
}   // namespace PCManFM

Q_DECLARE_METATYPE(PCManFM::ExplorerProps::AttrReport)

#endif
