#include "PageExpandOverlay.h"

#include <algorithm>   // for clamp, max, min
#include <cmath>       // for lround
#include <functional>  // for function
#include <string>      // for string

#include "control/Control.h"                   // for Control
#include "control/pagetype/PageTypeHandler.h"  // for PageTypeHandler
#include "control/settings/Settings.h"         // for Settings
#include "gui/MainWindow.h"                    // for MainWindow
#include "gui/PageView.h"                      // for XojPageView
#include "gui/XournalView.h"                   // for XournalView
#include "model/PageType.h"                    // for PageTypeFormat
#include "model/PdfMarginConfig.h"             // for PdfMarginConfig
#include "model/XojPage.h"                     // for XojPage
#include "util/Util.h"                         // for npos
#include "util/gtk4_helper.h"                  // for gtk_box_append, gtk_popover_set_child, gtk_widget_add_css_class
#include "util/i18n.h"                         // for _

namespace {
constexpr int HANDLE_SIZE_PX = 24;
constexpr int EDGE_GAP_PX = 8;
constexpr int VIEWPORT_MARGIN_PX = 14;
constexpr double MIN_VISIBLE_SPAN_PX = 40.0;

const char* tooltipForDirection(PageExpandDirection dir, bool quickMenuEnabled) {
    if (quickMenuEnabled) {
        switch (dir) {
            case PageExpandDirection::Left:
                return _("Expand page left (+50 mm) · Shift+Click to shrink\nRight-click for quick menu");
            case PageExpandDirection::Right:
                return _("Expand page right (+50 mm) · Shift+Click to shrink\nRight-click for quick menu");
            case PageExpandDirection::Bottom:
                return _("Expand page bottom (+50 mm) · Shift+Click to shrink\nRight-click for quick menu");
        }
    } else {
        switch (dir) {
            case PageExpandDirection::Left:
                return _("Expand page left (+50 mm) · Shift+Click to shrink\nRight-click for full options");
            case PageExpandDirection::Right:
                return _("Expand page right (+50 mm) · Shift+Click to shrink\nRight-click for full options");
            case PageExpandDirection::Bottom:
                return _("Expand page bottom (+50 mm) · Shift+Click to shrink\nRight-click for full options");
        }
    }
    return "";
}

GtkPositionType popoverPositionForDirection(PageExpandDirection dir) {
    switch (dir) {
        case PageExpandDirection::Left:
            return GTK_POS_RIGHT;
        case PageExpandDirection::Right:
            return GTK_POS_LEFT;
        case PageExpandDirection::Bottom:
            return GTK_POS_TOP;
    }
    return GTK_POS_BOTTOM;
}

bool canShrinkPdfDirection(const PdfMarginConfig& margins, PageExpandDirection dir) {
    switch (dir) {
        case PageExpandDirection::Left:
            return margins.left > 0.0;
        case PageExpandDirection::Right:
            return margins.right > 0.0;
        case PageExpandDirection::Bottom:
            return margins.bottom > 0.0;
    }
    return false;
}

struct MenuActionPayload {
    std::function<void()> action;
};

void onMenuButtonClicked(GtkButton*, gpointer userData) {
    if (auto* payload = static_cast<MenuActionPayload*>(userData); payload && payload->action) {
        payload->action();
    }
}

void destroyMenuActionPayload(gpointer userData, GClosure*) { delete static_cast<MenuActionPayload*>(userData); }

GtkWidget* createPopoverMenuButton(const std::string& labelText, std::function<void()> onClick, bool sensitive = true) {
    GtkWidget* btn = gtk_button_new_with_label(labelText.c_str());
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    gtk_widget_add_css_class(btn, "flat");
    gtk_widget_set_can_focus(btn, FALSE);
    gtk_widget_set_sensitive(btn, sensitive ? TRUE : FALSE);
    if (GtkWidget* child = gtk_bin_get_child(GTK_BIN(btn))) {
        gtk_widget_set_halign(child, GTK_ALIGN_START);
    }
    g_signal_connect_data(btn, "clicked", G_CALLBACK(onMenuButtonClicked),
                          new MenuActionPayload{std::move(onClick)}, destroyMenuActionPayload, GConnectFlags(0));
    return btn;
}
}  // namespace

PageExpandOverlay::PageExpandOverlay(MainWindow* mainWindow, GtkOverlay* overlay):
        mainWindow(mainWindow), overlay(overlay, xoj::util::ref) {
    const std::array<PageExpandDirection, 3> dirs = {
            PageExpandDirection::Left,
            PageExpandDirection::Right,
            PageExpandDirection::Bottom,
    };

    auto trackSignal = [this](GObject* obj, gulong sigId) {
        if (obj && sigId != 0) {
            signals.emplace_back(xoj::util::GObjectSPtr<GObject>(obj, xoj::util::ref), sigId);
        }
    };

    trackSignal(G_OBJECT(overlay),
                g_signal_connect(overlay, "get-child-position", G_CALLBACK(getOverlayPosition), this));

    for (size_t i = 0; i < dirs.size(); ++i) {
        auto& h = handles[i];
        h.dir = dirs[i];
        h.button.reset(gtk_button_new_with_label("+"), xoj::util::adopt);
        gtk_widget_set_can_focus(h.button.get(), FALSE);
        gtk_widget_set_size_request(h.button.get(), HANDLE_SIZE_PX, HANDLE_SIZE_PX);
        gtk_widget_add_css_class(h.button.get(), "page-expand-button");
        g_object_set_data(G_OBJECT(h.button.get()), "expand-dir",
                          GINT_TO_POINTER(static_cast<int>(h.dir)));

        trackSignal(G_OBJECT(h.button.get()),
                    g_signal_connect(h.button.get(), "clicked", G_CALLBACK(onHandleClicked), this));
        trackSignal(G_OBJECT(h.button.get()),
                    g_signal_connect(h.button.get(), "button-press-event", G_CALLBACK(onHandleButtonPress), this));

        gtk_overlay_add_overlay(this->overlay.get(), h.button.get());
        gtk_widget_hide(h.button.get());
    }
    refreshTooltips();

    if (auto* xournal = mainWindow->getXournal(); xournal && xournal->getWidget()) {
        if (GtkWidget* sw = gtk_widget_get_ancestor(xournal->getWidget(), GTK_TYPE_SCROLLED_WINDOW)) {
            auto* scrolled = GTK_SCROLLED_WINDOW(sw);
            auto onViewportChanged = G_CALLBACK(+[](GObject*, gpointer userData) {
                static_cast<PageExpandOverlay*>(userData)->updatePositions();
            });
            auto onSizeAllocate = G_CALLBACK(+[](GtkWidget*, GtkAllocation*, gpointer userData) {
                static_cast<PageExpandOverlay*>(userData)->updatePositions();
            });

            if (GtkAdjustment* hadj = gtk_scrolled_window_get_hadjustment(scrolled)) {
                trackSignal(G_OBJECT(hadj), g_signal_connect(hadj, "value-changed", onViewportChanged, this));
                trackSignal(G_OBJECT(hadj), g_signal_connect(hadj, "changed", onViewportChanged, this));
            }
            if (GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(scrolled)) {
                trackSignal(G_OBJECT(vadj), g_signal_connect(vadj, "value-changed", onViewportChanged, this));
                trackSignal(G_OBJECT(vadj), g_signal_connect(vadj, "changed", onViewportChanged, this));
            }
            trackSignal(G_OBJECT(sw), g_signal_connect(sw, "size-allocate", onSizeAllocate, this));
        }
    }
}

PageExpandOverlay::~PageExpandOverlay() {
    dismissQuickMenu();

    for (auto& [obj, sigId]: signals) {
        if (obj && sigId != 0 && g_signal_handler_is_connected(obj.get(), sigId)) {
            g_signal_handler_disconnect(obj.get(), sigId);
        }
    }
    signals.clear();

    if (overlay) {
        for (auto& h: handles) {
            if (h.button) {
                gtk_overlay_remove_overlay(overlay.get(), h.button.get());
            }
        }
    }
}

void PageExpandOverlay::setEnabled(bool enable) {
    if (this->enabled == enable) {
        return;
    }
    this->enabled = enable;
    updatePositions();
}

void PageExpandOverlay::refreshTooltips() {
    const bool quickMenu =
            (mainWindow && mainWindow->getControl()) ? mainWindow->getControl()->isPageExpandQuickMenu() : false;
    for (auto& h: handles) {
        if (h.button) {
            gtk_widget_set_tooltip_text(h.button.get(), tooltipForDirection(h.dir, quickMenu));
        }
    }
}

void PageExpandOverlay::dismissQuickMenu() {
    if (quickMenuPopover) {
        gtk_popover_popdown(GTK_POPOVER(quickMenuPopover.get()));
        gtk_widget_destroy(quickMenuPopover.get());
        quickMenuPopover.reset();
    }
}

void PageExpandOverlay::hideAll() {
    if (quickMenuPopover) {
        gtk_popover_popdown(GTK_POPOVER(quickMenuPopover.get()));
    }
    for (auto& h: handles) {
        if (h.visible) {
            h.visible = false;
            gtk_widget_hide(h.button.get());
        }
    }
}

void PageExpandOverlay::applyHandleState(Handle& handle, bool show, int x, int y) {
    if (!show) {
        if (handle.visible) {
            handle.visible = false;
            gtk_widget_hide(handle.button.get());
        }
        return;
    }

    const bool moved = (!handle.visible || handle.position.x != x || handle.position.y != y);
    handle.position = {x, y};
    if (!handle.visible) {
        handle.visible = true;
        gtk_widget_show(handle.button.get());
    }
    if (moved) {
        gtk_widget_queue_resize(handle.button.get());
    }
}

void PageExpandOverlay::updatePositions() {
    auto* control = mainWindow ? mainWindow->getControl() : nullptr;
    auto* xournal = mainWindow ? mainWindow->getXournal() : nullptr;
    if (!enabled || !control || !xournal || !xournal->getWidget()) {
        hideAll();
        return;
    }
    if (control->getSettings() && control->getSettings()->isPresentationMode()) {
        hideAll();
        return;
    }

    const size_t currentPage = xournal->getCurrentPage();
    const XojPageView* pv = (currentPage != npos) ? xournal->getViewFor(currentPage) : nullptr;
    if (!pv) {
        hideAll();
        return;
    }

    GtkWidget* sw = gtk_widget_get_ancestor(xournal->getWidget(), GTK_TYPE_SCROLLED_WINDOW);
    if (!sw || !gtk_widget_get_realized(sw)) {
        hideAll();
        return;
    }

    auto* scrolled = GTK_SCROLLED_WINDOW(sw);
    GtkAdjustment* hadj = gtk_scrolled_window_get_hadjustment(scrolled);
    GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(scrolled);
    if (!hadj || !vadj) {
        hideAll();
        return;
    }

    const double scrollX = gtk_adjustment_get_value(hadj);
    const double scrollY = gtk_adjustment_get_value(vadj);
    const double viewW = gtk_adjustment_get_page_size(hadj);
    const double viewH = gtk_adjustment_get_page_size(vadj);
    if (viewW <= 0.0 || viewH <= 0.0) {
        hideAll();
        return;
    }

    const auto pagePos = pv->getPixelPosition();
    const double leftEdge = static_cast<double>(pagePos.x) - scrollX;
    const double rightEdge = static_cast<double>(pagePos.x + pv->getDisplayWidth()) - scrollX;
    const double topEdge = static_cast<double>(pagePos.y) - scrollY;
    const double bottomEdge = static_cast<double>(pagePos.y + pv->getDisplayHeight()) - scrollY;

    const double visTop = std::max(topEdge, static_cast<double>(VIEWPORT_MARGIN_PX));
    const double visBottom = std::min(bottomEdge, viewH - static_cast<double>(VIEWPORT_MARGIN_PX));
    const double visLeft = std::max(leftEdge, static_cast<double>(VIEWPORT_MARGIN_PX));
    const double visRight = std::min(rightEdge, viewW - static_cast<double>(VIEWPORT_MARGIN_PX));

    const bool vSpanOk = (visBottom - visTop) >= MIN_VISIBLE_SPAN_PX;
    const bool hSpanOk = (visRight - visLeft) >= MIN_VISIBLE_SPAN_PX;

    const int midY = static_cast<int>(std::lround((visTop + visBottom) * 0.5)) - HANDLE_SIZE_PX / 2;
    const int midX = static_cast<int>(std::lround((visLeft + visRight) * 0.5)) - HANDLE_SIZE_PX / 2;

    // Left handle (just outside left edge of active page)
    const int leftX = static_cast<int>(std::lround(leftEdge)) - EDGE_GAP_PX - HANDLE_SIZE_PX;
    const bool showLeft =
            vSpanOk && leftX >= 4 && (leftX + HANDLE_SIZE_PX) <= static_cast<int>(viewW) - VIEWPORT_MARGIN_PX;
    applyHandleState(handles[0], showLeft, leftX, midY);

    // Right handle (just outside right edge of active page)
    const int rightX = static_cast<int>(std::lround(rightEdge)) + EDGE_GAP_PX;
    const bool showRight =
            vSpanOk && rightX >= 4 && (rightX + HANDLE_SIZE_PX) <= static_cast<int>(viewW) - VIEWPORT_MARGIN_PX;
    applyHandleState(handles[1], showRight, rightX, midY);

    // Bottom handle (just below bottom edge of active page)
    const int bottomY = static_cast<int>(std::lround(bottomEdge)) + EDGE_GAP_PX;
    const bool showBottom =
            hSpanOk && bottomY >= 4 && (bottomY + HANDLE_SIZE_PX) <= static_cast<int>(viewH) - VIEWPORT_MARGIN_PX;
    applyHandleState(handles[2], showBottom, midX, bottomY);
}

void PageExpandOverlay::showQuickMenu(GtkWidget* anchorButton, PageExpandDirection dir) {
    auto* ctrl = mainWindow ? mainWindow->getControl() : nullptr;
    if (!ctrl) {
        return;
    }
    auto const& currentPage = ctrl->getCurrentPage();
    if (!currentPage) {
        return;
    }

    dismissQuickMenu();

    GtkWidget* pop = gtk_popover_new(anchorButton);
    quickMenuPopover.reset(pop, xoj::util::adopt);
    gtk_popover_set_autohide(GTK_POPOVER(pop), TRUE);
    gtk_popover_set_position(GTK_POPOVER(pop), popoverPositionForDirection(dir));

    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 6);

    auto popdown = [pop]() { gtk_popover_popdown(GTK_POPOVER(pop)); };

    const bool isPdf = currentPage->getBackgroundType().isPdfPage();
    if (isPdf) {
        const PdfMarginConfig margins = currentPage->getPdfMargins();
        PageTypeFormat activeFmt = margins.backgroundType.format;
        if (!margins.hasMargins() && ctrl->getSettings()) {
            activeFmt = PageTypeHandler::getPageTypeFormatForString(
                    ctrl->getSettings()->getPdfMarginBackgroundFormat());
        }

        const std::array<std::pair<PageTypeFormat, const char*>, 4> styles = {{
                {PageTypeFormat::Plain, _("Plain")},
                {PageTypeFormat::Graph, _("Graph")},
                {PageTypeFormat::Lined, _("Lined")},
                {PageTypeFormat::Dotted, _("Dotted")},
        }};

        for (const auto& [fmt, name]: styles) {
            std::string label = (fmt == activeFmt) ? (std::string("\xe2\x9c\x93 ") + name) : (std::string("   ") + name);
            gtk_box_append(GTK_BOX(vbox), createPopoverMenuButton(label, [ctrl, fmt, popdown]() {
                               popdown();
                               ctrl->setCurrentPdfMarginStyle(fmt);
                           }));
        }

        gtk_box_append(GTK_BOX(vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

        gtk_box_append(GTK_BOX(vbox),
                       createPopoverMenuButton(
                               _("Shrink (-50 mm)"),
                               [ctrl, dir, popdown]() {
                                   popdown();
                                   ctrl->expandCurrentPage(dir, true);
                               },
                               canShrinkPdfDirection(margins, dir)));

        gtk_box_append(GTK_BOX(vbox),
                       createPopoverMenuButton(
                               _("Reset Margins"),
                               [ctrl, popdown]() {
                                   popdown();
                                   ctrl->resetCurrentPdfPageMargins();
                               },
                               margins.hasMargins()));

        gtk_box_append(GTK_BOX(vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

        gtk_box_append(GTK_BOX(vbox), createPopoverMenuButton(_("PDF Page Margins..."), [ctrl, popdown]() {
                           popdown();
                           ctrl->openPageExpandDialog();
                       }));
    } else {
        gtk_box_append(GTK_BOX(vbox), createPopoverMenuButton(_("Shrink (-50 mm)"), [ctrl, dir, popdown]() {
                           popdown();
                           ctrl->expandCurrentPage(dir, true);
                       }));

        gtk_box_append(GTK_BOX(vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

        gtk_box_append(GTK_BOX(vbox), createPopoverMenuButton(_("Paper Format..."), [ctrl, popdown]() {
                           popdown();
                           ctrl->openPageExpandDialog();
                       }));
    }

    gtk_popover_set_child(GTK_POPOVER(pop), vbox);
    gtk_widget_show_all(vbox);
    gtk_popover_popup(GTK_POPOVER(pop));
}

gboolean PageExpandOverlay::getOverlayPosition(GtkOverlay* overlay, GtkWidget* widget, GdkRectangle* allocation,
                                               PageExpandOverlay* self) {
    const Handle* matched = nullptr;
    for (const auto& h: self->handles) {
        if (h.button.get() == widget) {
            matched = &h;
            break;
        }
    }
    if (!matched) {
        return FALSE;
    }

    GtkRequisition natural{};
    gtk_widget_get_preferred_size(widget, nullptr, &natural);
    allocation->width = std::max(natural.width, HANDLE_SIZE_PX);
    allocation->height = std::max(natural.height, HANDLE_SIZE_PX);

    int ox = matched->position.x;
    int oy = matched->position.y;
    if (auto* xournal = self->mainWindow->getXournal(); xournal && xournal->getWidget()) {
        if (GtkWidget* sw = gtk_widget_get_ancestor(xournal->getWidget(), GTK_TYPE_SCROLLED_WINDOW)) {
            if (!gtk_widget_translate_coordinates(sw, GTK_WIDGET(overlay), ox, oy, &ox, &oy)) {
                return FALSE;
            }
        }
    }
    allocation->x = ox;
    allocation->y = oy;
    return TRUE;
}

void PageExpandOverlay::onHandleClicked(GtkButton* button, PageExpandOverlay* self) {
    GdkModifierType state{};
    const bool shrink = gtk_get_current_event_state(&state) && ((state & GDK_SHIFT_MASK) != 0);
    const auto dir = static_cast<PageExpandDirection>(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "expand-dir")));
    if (auto* ctrl = self->mainWindow->getControl()) {
        ctrl->expandCurrentPage(dir, shrink);
    }
}

gboolean PageExpandOverlay::onHandleButtonPress(GtkWidget* widget, GdkEventButton* event, PageExpandOverlay* self) {
    if (event && event->type == GDK_BUTTON_PRESS && event->button == 3) {
        if (auto* ctrl = self->mainWindow->getControl()) {
            if (ctrl->isPageExpandQuickMenu()) {
                const auto dir =
                        static_cast<PageExpandDirection>(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget), "expand-dir")));
                self->showQuickMenu(widget, dir);
            } else {
                ctrl->openPageExpandDialog();
            }
        }
        return TRUE;
    }
    return FALSE;
}
