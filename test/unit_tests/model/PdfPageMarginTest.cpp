#include <limits>
#include <memory>

#include <gtest/gtest.h>

#include "model/Layer.h"
#include "model/PageType.h"
#include "model/PdfMarginConfig.h"
#include "model/Point.h"
#include "model/Stroke.h"
#include "model/XojPage.h"
#include "undo/PdfPageMarginUndoAction.h"
#include "util/Color.h"

namespace {

TEST(PdfPageMarginTest, DefaultConfigHasNoMargins) {
    const PdfMarginConfig cfg;
    EXPECT_FALSE(cfg.hasMargins());
    EXPECT_DOUBLE_EQ(cfg.left, 0.0);
    EXPECT_DOUBLE_EQ(cfg.right, 0.0);
    EXPECT_DOUBLE_EQ(cfg.bottom, 0.0);
    EXPECT_EQ(cfg.backgroundType.format, PageTypeFormat::Plain);
    EXPECT_TRUE(cfg.drawSeparatorLine);
}

TEST(PdfPageMarginTest, SanitizeClampsInvalidDimensionsAndSpecialBackgrounds) {
    PdfMarginConfig cfg;
    cfg.left = -50.0;
    cfg.right = std::numeric_limits<double>::quiet_NaN();
    cfg.bottom = 120.0;
    cfg.backgroundType = PageType{PageTypeFormat::Pdf};

    const PdfMarginConfig clean = cfg.sanitized();
    EXPECT_DOUBLE_EQ(clean.left, 0.0);
    EXPECT_DOUBLE_EQ(clean.right, 0.0);
    EXPECT_DOUBLE_EQ(clean.bottom, 120.0);
    EXPECT_EQ(clean.backgroundType.format, PageTypeFormat::Plain);
    EXPECT_TRUE(clean.hasMargins());
}

TEST(PdfPageMarginTest, ClonePreservesMarginsAndNonPdfClearsThem) {
    XojPage page(595.0, 842.0);
    page.setBackgroundPdfPageNr(0);

    PdfMarginConfig cfg;
    cfg.left = 180.0;
    cfg.bottom = 100.0;
    cfg.backgroundType = PageType{PageTypeFormat::Graph};
    cfg.backgroundType.config = "f1=20.0";
    cfg.backgroundColor = Color(0xf8f9faU);
    page.setPdfMargins(cfg);

    std::unique_ptr<XojPage> cloned(page.clone());
    EXPECT_EQ(cloned->getPdfMargins(), cfg);

    cloned->setBackgroundType(PageType{PageTypeFormat::Lined});
    EXPECT_FALSE(cloned->getPdfMargins().hasMargins());
}

TEST(PdfPageMarginTest, ApplyMarginsExpandsPageAndShiftsElementsOnLeftMargin) {
    XojPage page(600.0, 800.0);
    page.setBackgroundPdfPageNr(0);

    auto stroke = std::make_unique<Stroke>();
    stroke->addPoint(Point(100.0, 200.0));
    stroke->addPoint(Point(250.0, 300.0));
    const Stroke* strokePtr = stroke.get();
    page.getLayers().front()->addElement(std::move(stroke));

    // Add left + right + bottom margins
    PdfMarginConfig m1;
    m1.left = 150.0;
    m1.right = 100.0;
    m1.bottom = 80.0;
    m1.backgroundType = PageType{PageTypeFormat::Graph};
    PdfPageMarginUndoAction::applyMarginsToPage(page, m1);

    EXPECT_DOUBLE_EQ(page.getWidth(), 850.0);
    EXPECT_DOUBLE_EQ(page.getHeight(), 880.0);
    EXPECT_EQ(page.getPdfMargins(), m1);
    EXPECT_DOUBLE_EQ(strokePtr->getPoint(0).x, 250.0);
    EXPECT_DOUBLE_EQ(strokePtr->getPoint(0).y, 200.0);
    EXPECT_DOUBLE_EQ(strokePtr->getPoint(1).x, 400.0);

    // Re-edit margins: switch from left=150 to right=200 only -> native size preserved, strokes shifted back
    PdfMarginConfig m2;
    m2.right = 200.0;
    PdfPageMarginUndoAction::applyMarginsToPage(page, m2);

    EXPECT_DOUBLE_EQ(page.getWidth(), 800.0);
    EXPECT_DOUBLE_EQ(page.getHeight(), 800.0);
    EXPECT_DOUBLE_EQ(strokePtr->getPoint(0).x, 100.0);
    EXPECT_DOUBLE_EQ(strokePtr->getPoint(1).x, 250.0);

    // Clear all margins -> exact original page size restored
    PdfPageMarginUndoAction::applyMarginsToPage(page, PdfMarginConfig{});
    EXPECT_DOUBLE_EQ(page.getWidth(), 600.0);
    EXPECT_DOUBLE_EQ(page.getHeight(), 800.0);
    EXPECT_FALSE(page.getPdfMargins().hasMargins());
}

}  // namespace
