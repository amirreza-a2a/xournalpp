/*
 * Xournal++
 *
 * Undo action for non-destructive PDF page margin changes (single or multi-page)
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string>  // for string
#include <vector>  // for vector

#include "model/PageRef.h"          // for PageRef
#include "model/PdfMarginConfig.h"  // for PdfMarginConfig

#include "UndoAction.h"  // for UndoAction

class Control;
class XojPage;

class PdfPageMarginUndoAction: public UndoAction {
public:
    struct PageState {
        PageRef page;
        double otherWidth = 0.0;
        double otherHeight = 0.0;
        PdfMarginConfig otherMargins;
    };

    explicit PdfPageMarginUndoAction(std::vector<PageState> entries);
    ~PdfPageMarginUndoAction() override;

    /**
     * Apply newMargins to a PDF page non-destructively:
     * updates page size relative to its native PDF dimensions and shifts all existing
     * elements horizontally by (newMargins.left - oldMargins.left) so annotations stay
     * aligned with the PDF content.
     */
    static void applyMarginsToPage(XojPage& page, const PdfMarginConfig& newMargins);

public:
    bool undo(Control* control) override;
    bool redo(Control* control) override;

    std::string getText() override;

private:
    bool swapStates(Control* control);

    std::vector<PageState> entries;
};
