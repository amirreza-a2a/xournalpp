#include "PdfPageMarginUndoAction.h"

#include <algorithm>  // for max
#include <utility>    // for exchange, move

#include "control/Control.h"  // for Control
#include "model/Document.h"   // for Document
#include "model/Element.h"    // for Element
#include "model/Layer.h"      // for Layer
#include "model/XojPage.h"    // for XojPage
#include "util/Util.h"        // for npos
#include "util/i18n.h"        // for _

namespace {

void shiftPageElements(XojPage& page, double dx, double dy) {
    if (dx == 0.0 && dy == 0.0) {
        return;
    }
    for (Layer* layer: page.getLayers()) {
        for (auto& element: layer->getElements()) {
            element->move(dx, dy);
        }
    }
}

}  // namespace

PdfPageMarginUndoAction::PdfPageMarginUndoAction(std::vector<PageState> entries):
        UndoAction("PdfPageMarginUndoAction"), entries(std::move(entries)) {
    if (!this->entries.empty()) {
        this->page = this->entries.front().page;
    }
}

PdfPageMarginUndoAction::~PdfPageMarginUndoAction() = default;

void PdfPageMarginUndoAction::applyMarginsToPage(XojPage& page, const PdfMarginConfig& newMargins) {
    const PdfMarginConfig oldMargins = page.getPdfMargins();
    const PdfMarginConfig sanitized = newMargins.sanitized();

    const double nativeWidth = std::max(1.0, page.getWidth() - oldMargins.left - oldMargins.right);
    const double nativeHeight = std::max(1.0, page.getHeight() - oldMargins.bottom);

    const double dx = sanitized.left - oldMargins.left;
    shiftPageElements(page, dx, 0.0);

    page.setPdfMargins(sanitized);
    page.setSize(nativeWidth + sanitized.left + sanitized.right, nativeHeight + sanitized.bottom);
}

auto PdfPageMarginUndoAction::swapStates(Control* control) -> bool {
    Document* doc = control->getDocument();
    std::vector<size_t> changedPages;
    changedPages.reserve(this->entries.size());

    doc->lock();
    for (auto& entry: this->entries) {
        if (!entry.page) {
            continue;
        }
        const auto pageNr = doc->indexOf(entry.page);
        if (pageNr == npos) {
            continue;
        }

        const double curW = entry.page->getWidth();
        const double curH = entry.page->getHeight();
        const PdfMarginConfig curMargins = entry.page->getPdfMargins();

        const double targetW = std::exchange(entry.otherWidth, curW);
        const double targetH = std::exchange(entry.otherHeight, curH);
        const PdfMarginConfig targetMargins = std::exchange(entry.otherMargins, curMargins);

        const double dx = targetMargins.left - curMargins.left;
        shiftPageElements(*entry.page, dx, 0.0);

        entry.page->setPdfMargins(targetMargins);
        entry.page->setSize(targetW, targetH);

        changedPages.push_back(pageNr);
    }
    doc->unlock();

    if (changedPages.empty()) {
        return false;
    }

    for (size_t pageNr: changedPages) {
        control->firePageSizeChanged(pageNr);
        control->firePageChanged(pageNr);
    }

    return true;
}

auto PdfPageMarginUndoAction::undo(Control* control) -> bool { return swapStates(control); }

auto PdfPageMarginUndoAction::redo(Control* control) -> bool { return swapStates(control); }

auto PdfPageMarginUndoAction::getText() -> std::string { return _("PDF page margins changed"); }
