/*
 * Xournal++
 *
 * Non-destructive margin configuration for PDF background pages
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cmath>  // for isfinite

#include "model/PageType.h"  // for PageType, PageTypeFormat
#include "util/Color.h"      // for Color, Colors

struct PdfMarginConfig {
    double left = 0.0;
    double right = 0.0;
    double bottom = 0.0;
    PageType backgroundType{PageTypeFormat::Plain};
    Color backgroundColor{Colors::white};
    bool drawSeparatorLine = true;

    constexpr bool hasMargins() const noexcept { return left > 0.0 || right > 0.0 || bottom > 0.0; }

    PdfMarginConfig sanitized() const {
        auto cleanDim = [](double v) -> double { return (std::isfinite(v) && v > 0.0) ? v : 0.0; };
        PdfMarginConfig out = *this;
        out.left = cleanDim(left);
        out.right = cleanDim(right);
        out.bottom = cleanDim(bottom);
        if (out.backgroundType.isSpecial()) {
            out.backgroundType = PageType{PageTypeFormat::Plain};
        }
        return out;
    }

    bool operator==(const PdfMarginConfig& other) const {
        return left == other.left && right == other.right && bottom == other.bottom &&
               backgroundType == other.backgroundType && backgroundColor == other.backgroundColor &&
               drawSeparatorLine == other.drawSeparatorLine;
    }

    bool operator!=(const PdfMarginConfig& other) const { return !(*this == other); }
};
