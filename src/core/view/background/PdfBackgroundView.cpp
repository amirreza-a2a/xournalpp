#include "PdfBackgroundView.h"

#include <algorithm>  // for max
#include <utility>    // for move

#include <glib.h>  // for g_warning

#include "control/PdfCache.h"                // for PdfCache
#include "util/Assert.h"                     // for xoj_assert
#include "view/background/BackgroundView.h"  // for BackgroundView, view

using namespace xoj::view;

PdfBackgroundView::PdfBackgroundView(double pageWidth, double pageHeight, size_t pageNo, PdfCache* pdfCache,
                                     PdfMarginConfig margins, bool showRuling):
        BackgroundView(pageWidth, pageHeight),
        pageNo(pageNo),
        pdfCache(pdfCache),
        margins(std::move(margins)),
        showRuling(showRuling) {}

void PdfBackgroundView::drawMarginBackground(cairo_t* cr, double pageWidth, double pageHeight,
                                             const PdfMarginConfig& margins, bool showRuling) {
    if (!margins.hasMargins()) {
        return;
    }
    const double pdfWidth = std::max(0.0, pageWidth - margins.left - margins.right);
    const double pdfHeight = std::max(0.0, pageHeight - margins.bottom);

    cairo_save(cr);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    cairo_rectangle(cr, 0.0, 0.0, pageWidth, pageHeight);
    if (pdfWidth > 0.0 && pdfHeight > 0.0) {
        cairo_rectangle(cr, margins.left, 0.0, pdfWidth, pdfHeight);
    }
    cairo_clip(cr);

    const PageType pt = showRuling ? margins.backgroundType : PageType{PageTypeFormat::Plain};
    if (auto marginView = BackgroundView::createRuled(pageWidth, pageHeight, margins.backgroundColor, pt)) {
        marginView->draw(cr);
    }
    cairo_restore(cr);
}

void PdfBackgroundView::drawMarginSeparator(cairo_t* cr, double pageWidth, double pageHeight,
                                            const PdfMarginConfig& margins) {
    if (!margins.hasMargins() || !margins.drawSeparatorLine) {
        return;
    }
    const double pdfWidth = std::max(0.0, pageWidth - margins.left - margins.right);
    const double pdfHeight = std::max(0.0, pageHeight - margins.bottom);
    if (pdfWidth <= 0.0 || pdfHeight <= 0.0) {
        return;
    }

    cairo_save(cr);
    cairo_set_source_rgba(cr, 0.65, 0.65, 0.65, 0.85);
    cairo_set_line_width(cr, 0.75);
    if (margins.left > 0.0) {
        cairo_move_to(cr, margins.left, 0.0);
        cairo_line_to(cr, margins.left, pdfHeight);
    }
    if (margins.right > 0.0) {
        cairo_move_to(cr, margins.left + pdfWidth, 0.0);
        cairo_line_to(cr, margins.left + pdfWidth, pdfHeight);
    }
    if (margins.bottom > 0.0) {
        cairo_move_to(cr, margins.left, pdfHeight);
        cairo_line_to(cr, margins.left + pdfWidth, pdfHeight);
    }
    cairo_stroke(cr);
    cairo_restore(cr);
}

void PdfBackgroundView::draw(cairo_t* cr) const {
    const double pdfWidth = std::max(0.0, pageWidth - margins.left - margins.right);
    const double pdfHeight = std::max(0.0, pageHeight - margins.bottom);

    if (margins.hasMargins()) {
        drawMarginBackground(cr, pageWidth, pageHeight, margins, showRuling);
    }

    if (pdfCache) {
        // get zoom from cairo
        cairo_matrix_t matrix = {0};
        cairo_get_matrix(cr, &matrix);
        xoj_assert(matrix.xx == matrix.yy && matrix.xy == 0.0 && matrix.yx == 0.0);  // Homothety matrix
        double scaleX;
        double scaleY;
        cairo_surface_get_device_scale(cairo_get_target(cr), &scaleX, &scaleY);
        xoj_assert(scaleX == scaleY);
        double pixelsPerPageUnit = matrix.xx * scaleX;
        if (margins.left > 0.0) {
            cairo_save(cr);
            cairo_translate(cr, margins.left, 0.0);
            pdfCache->render(cr, pageNo, pixelsPerPageUnit, pdfWidth, pdfHeight);
            cairo_restore(cr);
        } else {
            pdfCache->render(cr, pageNo, pixelsPerPageUnit, pdfWidth, pdfHeight);
        }
    } else {
        g_warning("PdfBackgroundView::draw Missing pdf cache: cannot render the pdf page");
        if (margins.left > 0.0) {
            cairo_save(cr);
            cairo_translate(cr, margins.left, 0.0);
            PdfCache::renderMissingPdfPage(cr, pdfWidth, pdfHeight);
            cairo_restore(cr);
        } else {
            PdfCache::renderMissingPdfPage(cr, pdfWidth, pdfHeight);
        }
    }

    if (margins.hasMargins()) {
        drawMarginSeparator(cr, pageWidth, pageHeight, margins);
    }
}
