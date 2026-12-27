/*
 * Xournal++
 *
 * Dialog to configure non-destructive PDF page margins
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <functional>  // for function

#include <gtk/gtk.h>  // for GtkWindow, GtkWidget

#include "model/PdfMarginConfig.h"  // for PdfMarginConfig
#include "util/raii/GtkWindowUPtr.h"

namespace xoj::popup {

class PdfMarginDialog {
public:
    using Callback = std::function<void(const PdfMarginConfig&, bool /* applyToAllPdfPages */)>;

    PdfMarginDialog(const PdfMarginConfig& initialMargins, Callback callback);

    inline GtkWindow* getWindow() const { return window.get(); }

private:
    PdfMarginConfig readConfigFromWidgets() const;
    void setMarginsMm(double leftMm, double rightMm, double bottomMm);

private:
    xoj::util::GtkWindowUPtr window;
    Callback callback;

    GtkWidget* spinLeft = nullptr;
    GtkWidget* spinRight = nullptr;
    GtkWidget* spinBottom = nullptr;
    GtkWidget* comboPattern = nullptr;
    GtkWidget* colorButton = nullptr;
    GtkWidget* checkSeparator = nullptr;
    GtkWidget* checkApplyAll = nullptr;
};

}  // namespace xoj::popup
