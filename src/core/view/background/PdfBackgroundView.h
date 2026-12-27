/*
 * Xournal++
 *
 * Displays a pdf background
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>  // for size_t

#include <cairo.h>  // for cairo_t

#include "BackgroundView.h"         // for BackgroundView
#include "model/PdfMarginConfig.h"  // for PdfMarginConfig

class PdfCache;

namespace xoj {
namespace view {

class PdfBackgroundView: public BackgroundView {
public:
    PdfBackgroundView(double pageWidth, double pageHeight, size_t pageNo, PdfCache* pdfCache = nullptr,
                      PdfMarginConfig margins = {}, bool showRuling = true);
    virtual ~PdfBackgroundView() = default;

    /**
     * @brief Draws the background on the entire mask represented by the cairo context cr
     */
    void draw(cairo_t* cr) const override;

    /**
     * @brief Draws only the margin region background (leaving the PDF area untouched/transparent).
     */
    static void drawMarginBackground(cairo_t* cr, double pageWidth, double pageHeight, const PdfMarginConfig& margins,
                                     bool showRuling);

    /**
     * @brief Draws subtle separator lines along the edges between the PDF region and any active margins.
     */
    static void drawMarginSeparator(cairo_t* cr, double pageWidth, double pageHeight, const PdfMarginConfig& margins);

private:
    size_t pageNo;
    PdfCache* pdfCache = nullptr;
    PdfMarginConfig margins;
    bool showRuling = true;
};

};  // namespace view
};  // namespace xoj
