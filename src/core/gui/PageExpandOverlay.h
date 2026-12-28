/*
 * Xournal++
 *
 * Quick-click '+' page expansion handles rendered outside the active page edges
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <array>    // for array
#include <utility>  // for pair
#include <vector>   // for vector

#include <gdk/gdk.h>  // for GdkEventButton, GdkRectangle
#include <glib.h>     // for gboolean, gulong
#include <gtk/gtk.h>  // for GtkOverlay, GtkWidget

#include "util/Point.h"             // for Point
#include "util/raii/GObjectSPtr.h"  // for GObjectSPtr, WidgetSPtr

class MainWindow;

enum class PageExpandDirection : unsigned char {
    Left = 0,
    Right = 1,
    Bottom = 2,
};

/**
 * Displays subtle '+' buttons just outside the Left, Right, and Bottom edges of
 * the currently selected page so users can expand (or Shift+Click shrink) PDF or
 * regular pages with one click.
 */
class PageExpandOverlay {
public:
    PageExpandOverlay(MainWindow* mainWindow, GtkOverlay* overlay);
    PageExpandOverlay(const PageExpandOverlay&) = delete;
    PageExpandOverlay& operator=(const PageExpandOverlay&) = delete;
    PageExpandOverlay(PageExpandOverlay&&) = delete;
    PageExpandOverlay& operator=(PageExpandOverlay&&) = delete;
    ~PageExpandOverlay();

    /**
     * Recompute handle visibility and positions from the current page and viewport.
     */
    void updatePositions();

    void setEnabled(bool enabled);
    [[nodiscard]] bool isEnabled() const noexcept { return enabled; }

    /**
     * Refresh button tooltips (e.g. when the optional right-click quick menu setting changes).
     */
    void refreshTooltips();

private:
    struct Handle {
        PageExpandDirection dir{};
        xoj::util::WidgetSPtr button;
        xoj::util::Point<int> position{};
        bool visible = false;
    };

    static gboolean getOverlayPosition(GtkOverlay* overlay, GtkWidget* widget, GdkRectangle* allocation,
                                       PageExpandOverlay* self);
    static void onHandleClicked(GtkButton* button, PageExpandOverlay* self);
    static gboolean onHandleButtonPress(GtkWidget* widget, GdkEventButton* event, PageExpandOverlay* self);

    void showQuickMenu(GtkWidget* anchorButton, PageExpandDirection dir);
    void dismissQuickMenu();
    void hideAll();
    void applyHandleState(Handle& handle, bool show, int x, int y);

private:
    MainWindow* mainWindow;
    xoj::util::GObjectSPtr<GtkOverlay> overlay;
    std::array<Handle, 3> handles;
    std::vector<std::pair<xoj::util::GObjectSPtr<GObject>, gulong>> signals;
    xoj::util::WidgetSPtr quickMenuPopover;
    bool enabled = true;
};
