#include <algorithm>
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

TEST(PdfPageMarginTest, IncrementalQuickExpandAccumulatesMarginsAndShiftsElements) {
    constexpr double STEP_PT = 50.0 * (72.0 / 25.4);
    XojPage page(595.0, 842.0);
    page.setBackgroundPdfPageNr(0);

    auto stroke = std::make_unique<Stroke>();
    stroke->addPoint(Point(50.0, 75.0));
    const Stroke* strokePtr = stroke.get();
    page.getLayers().front()->addElement(std::move(stroke));

    // Quick-expand Left once, then Right once, then Bottom once
    PdfMarginConfig m1 = page.getPdfMargins();
    m1.left += STEP_PT;
    PdfPageMarginUndoAction::applyMarginsToPage(page, m1.sanitized());
    EXPECT_NEAR(page.getWidth(), 595.0 + STEP_PT, 1e-6);
    EXPECT_NEAR(strokePtr->getPoint(0).x, 50.0 + STEP_PT, 1e-6);

    PdfMarginConfig m2 = page.getPdfMargins();
    m2.right += STEP_PT;
    PdfPageMarginUndoAction::applyMarginsToPage(page, m2.sanitized());
    EXPECT_NEAR(page.getWidth(), 595.0 + 2.0 * STEP_PT, 1e-6);
    EXPECT_NEAR(strokePtr->getPoint(0).x, 50.0 + STEP_PT, 1e-6);

    PdfMarginConfig m3 = page.getPdfMargins();
    m3.bottom += STEP_PT;
    PdfPageMarginUndoAction::applyMarginsToPage(page, m3.sanitized());
    EXPECT_NEAR(page.getHeight(), 842.0 + STEP_PT, 1e-6);
    EXPECT_NEAR(strokePtr->getPoint(0).y, 75.0, 1e-6);
}

TEST(PdfPageMarginTest, RegularPageLeftExpansionShiftsElementsAndRestoresCleanly) {
    constexpr double STEP_PT = 50.0 * (72.0 / 25.4);
    XojPage page(595.0, 842.0);
    page.setBackgroundType(PageType{PageTypeFormat::Lined});

    auto stroke = std::make_unique<Stroke>();
    stroke->addPoint(Point(120.0, 180.0));
    const Stroke* strokePtr = stroke.get();
    page.getLayers().front()->addElement(std::move(stroke));

    // Simulate regular-page Left quick-expand
    page.setSize(page.getWidth() + STEP_PT, page.getHeight());
    for (Layer* layer: page.getLayers()) {
        for (const auto& elem: layer->getElements()) {
            elem->move(STEP_PT, 0.0);
        }
    }
    EXPECT_NEAR(page.getWidth(), 595.0 + STEP_PT, 1e-6);
    EXPECT_NEAR(strokePtr->getPoint(0).x, 120.0 + STEP_PT, 1e-6);
    EXPECT_FALSE(page.getPdfMargins().hasMargins());

    // Simulate undo (restore size & reverse shift)
    page.setSize(595.0, 842.0);
    for (Layer* layer: page.getLayers()) {
        for (const auto& elem: layer->getElements()) {
            elem->move(-STEP_PT, 0.0);
        }
    }
    EXPECT_DOUBLE_EQ(page.getWidth(), 595.0);
    EXPECT_DOUBLE_EQ(strokePtr->getPoint(0).x, 120.0);
}

TEST(PdfPageMarginTest, CopiedPdfBackgroundPreservesMarginsOnSubsequentExpand) {
    constexpr double STEP_PT = 50.0 * (72.0 / 25.4);
    XojPage source(595.0, 842.0);
    source.setBackgroundPdfPageNr(0);

    PdfMarginConfig initial;
    initial.right = 300.0;
    initial.backgroundType = PageType{PageTypeFormat::Graph};
    PdfPageMarginUndoAction::applyMarginsToPage(source, initial);

    // Mirror PageBackgroundChangeController::copyBackgroundFromOtherPage
    XojPage target(source.getWidth(), source.getHeight());
    target.setBackgroundType(source.getBackgroundType());
    target.setSize(source.getWidth(), source.getHeight());
    target.setBackgroundPdfPageNr(source.getPdfPageNr());
    target.setPdfMargins(source.getPdfMargins());

    EXPECT_DOUBLE_EQ(target.getWidth(), 895.0);
    EXPECT_EQ(target.getPdfMargins(), initial);

    // Subsequent quick-expand right must keep native width = 595.0 (no dead gap)
    PdfMarginConfig expanded = target.getPdfMargins();
    expanded.right += STEP_PT;
    PdfPageMarginUndoAction::applyMarginsToPage(target, expanded.sanitized());
    EXPECT_NEAR(target.getWidth(), 595.0 + 300.0 + STEP_PT, 1e-6);
    EXPECT_NEAR(target.getPdfMargins().right, 300.0 + STEP_PT, 1e-6);
}

TEST(PdfPageMarginTest, ShrinkClampsPdfMarginsAtZeroAndPreservesNativeSize) {
    constexpr double STEP_PT = 50.0 * (72.0 / 25.4);
    XojPage page(595.0, 842.0);
    page.setBackgroundPdfPageNr(0);

    auto stroke = std::make_unique<Stroke>();
    stroke->addPoint(Point(80.0, 100.0));
    const Stroke* strokePtr = stroke.get();
    page.getLayers().front()->addElement(std::move(stroke));

    PdfMarginConfig expanded;
    expanded.left = 80.0;
    expanded.right = STEP_PT;
    expanded.bottom = 40.0;
    expanded.backgroundType = PageType{PageTypeFormat::Graph};
    PdfPageMarginUndoAction::applyMarginsToPage(page, expanded);
    EXPECT_DOUBLE_EQ(strokePtr->getPoint(0).x, 160.0);

    // Shrink Left by STEP_PT (> 80.0): must clamp to 0.0 and shift elements back by -80.0
    PdfMarginConfig shrunk = page.getPdfMargins();
    shrunk.left -= STEP_PT;
    shrunk = shrunk.sanitized();
    PdfPageMarginUndoAction::applyMarginsToPage(page, shrunk);
    EXPECT_DOUBLE_EQ(page.getPdfMargins().left, 0.0);
    EXPECT_DOUBLE_EQ(strokePtr->getPoint(0).x, 80.0);
    EXPECT_NEAR(page.getWidth(), 595.0 + STEP_PT, 1e-6);

    // Shrink Right and Bottom past 0.0: native PDF dimensions must be restored exactly
    shrunk.right -= STEP_PT;
    shrunk.bottom -= STEP_PT;
    shrunk = shrunk.sanitized();
    PdfPageMarginUndoAction::applyMarginsToPage(page, shrunk);
    EXPECT_FALSE(page.getPdfMargins().hasMargins());
    EXPECT_DOUBLE_EQ(page.getWidth(), 595.0);
    EXPECT_DOUBLE_EQ(page.getHeight(), 842.0);
}

TEST(PdfPageMarginTest, RegularPageLeftShrinkClampsToMinDimensionAndShiftsElements) {
    constexpr double STEP_PT = 50.0 * (72.0 / 25.4);
    constexpr double MIN_PAGE_DIMENSION_PT = 100.0;
    XojPage page(180.0, 400.0);
    page.setBackgroundType(PageType{PageTypeFormat::Plain});

    auto stroke = std::make_unique<Stroke>();
    stroke->addPoint(Point(120.0, 150.0));
    const Stroke* strokePtr = stroke.get();
    page.getLayers().front()->addElement(std::move(stroke));

    // Shrink Left from 180.0 by ~141.73 -> clamps to 100.0, actual delta = -80.0
    const double oldW = page.getWidth();
    const double newW = std::max(MIN_PAGE_DIMENSION_PT, oldW - STEP_PT);
    const double shiftX = newW - oldW;
    page.setSize(newW, page.getHeight());
    for (Layer* layer: page.getLayers()) {
        for (const auto& elem: layer->getElements()) {
            elem->move(shiftX, 0.0);
        }
    }

    EXPECT_DOUBLE_EQ(page.getWidth(), 100.0);
    EXPECT_DOUBLE_EQ(shiftX, -80.0);
    EXPECT_DOUBLE_EQ(strokePtr->getPoint(0).x, 40.0);

    // Undo restores exact width and element position
    page.setSize(oldW, page.getHeight());
    for (Layer* layer: page.getLayers()) {
        for (const auto& elem: layer->getElements()) {
            elem->move(-shiftX, 0.0);
        }
    }
    EXPECT_DOUBLE_EQ(page.getWidth(), 180.0);
    EXPECT_DOUBLE_EQ(strokePtr->getPoint(0).x, 120.0);
}

}  // namespace
