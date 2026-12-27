#include "PdfMarginDialog.h"

#include <array>    // for array
#include <utility>  // for move

#include <gdk/gdk.h>  // for GdkRGBA

#include "util/Color.h"        // for rgb_to_GdkRGBA, GdkRGBA_to_argb
#include "util/gtk4_helper.h"  // for gtk_box_append
#include "util/i18n.h"         // for _

namespace xoj::popup {

namespace {
constexpr double PT_PER_MM = 72.0 / 25.4;

struct PatternEntry {
    PageTypeFormat format;
    const char* label;
};

constexpr std::array<PatternEntry, 7> PATTERN_ENTRIES = {{
        {PageTypeFormat::Plain, "Plain"},
        {PageTypeFormat::Graph, "Graph"},
        {PageTypeFormat::Ruled, "Ruled"},
        {PageTypeFormat::Lined, "Lined"},
        {PageTypeFormat::Dotted, "Dotted"},
        {PageTypeFormat::IsoGraph, "Isometric Graph"},
        {PageTypeFormat::IsoDotted, "Isometric Dotted"},
}};

GtkWidget* makeAlignedLabel(const char* text) {
    GtkWidget* label = gtk_label_new(text);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    return label;
}

GtkWidget* makeMmSpinButton(double initialPt) {
    GtkWidget* spin = gtk_spin_button_new_with_range(0.0, 500.0, 5.0);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(spin), 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin), initialPt / PT_PER_MM);
    gtk_widget_set_hexpand(spin, TRUE);
    return spin;
}
}  // namespace

PdfMarginDialog::PdfMarginDialog(const PdfMarginConfig& initialMargins, Callback callback):
        callback(std::move(callback)) {
    window.reset(GTK_WINDOW(gtk_dialog_new_with_buttons(_("PDF Page Margins"), nullptr, GTK_DIALOG_MODAL,
                                                        _("_Cancel"), GTK_RESPONSE_CANCEL, _("_Apply"),
                                                        GTK_RESPONSE_OK, nullptr)));
    gtk_dialog_set_default_response(GTK_DIALOG(window.get()), GTK_RESPONSE_OK);
    gtk_window_set_resizable(window.get(), FALSE);

    GtkWidget* contentArea = gtk_dialog_get_content_area(GTK_DIALOG(window.get()));
    gtk_container_set_border_width(GTK_CONTAINER(contentArea), 12);

    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_box_append(GTK_BOX(contentArea), vbox);

    GtkWidget* grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_box_append(GTK_BOX(vbox), grid);

    int row = 0;

    // Margin dimensions (mm)
    spinLeft = makeMmSpinButton(initialMargins.left);
    gtk_grid_attach(GTK_GRID(grid), makeAlignedLabel(_("Left margin (mm):")), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), spinLeft, 1, row, 1, 1);
    row++;

    spinRight = makeMmSpinButton(initialMargins.right);
    gtk_grid_attach(GTK_GRID(grid), makeAlignedLabel(_("Right margin (mm):")), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), spinRight, 1, row, 1, 1);
    row++;

    spinBottom = makeMmSpinButton(initialMargins.bottom);
    gtk_grid_attach(GTK_GRID(grid), makeAlignedLabel(_("Bottom margin (mm):")), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), spinBottom, 1, row, 1, 1);
    row++;

    // Quick presets row
    GtkWidget* presetBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    auto addPresetBtn = [&](const char* label, double l, double r, double b) {
        GtkWidget* btn = gtk_button_new_with_label(label);
        struct PresetData {
            PdfMarginDialog* dlg;
            double l, r, b;
        };
        auto* data = new PresetData{this, l, r, b};
        g_signal_connect_data(
                btn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer userData) {
                    auto* d = static_cast<PresetData*>(userData);
                    d->dlg->setMarginsMm(d->l, d->r, d->b);
                }),
                data, +[](gpointer userData, GClosure*) { delete static_cast<PresetData*>(userData); },
                static_cast<GConnectFlags>(0));
        gtk_box_append(GTK_BOX(presetBox), btn);
    };
    addPresetBtn(_("Left 70mm"), 70.0, 0.0, 0.0);
    addPresetBtn(_("Right 70mm"), 0.0, 70.0, 0.0);
    addPresetBtn(_("Bottom 80mm"), 0.0, 0.0, 80.0);
    addPresetBtn(_("Reset"), 0.0, 0.0, 0.0);
    gtk_grid_attach(GTK_GRID(grid), makeAlignedLabel(_("Presets:")), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), presetBox, 1, row, 1, 1);
    row++;

    // Pattern selector
    comboPattern = gtk_combo_box_text_new();
    int activeIdx = 0;
    for (size_t i = 0; i < PATTERN_ENTRIES.size(); ++i) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(comboPattern), _(PATTERN_ENTRIES[i].label));
        if (PATTERN_ENTRIES[i].format == initialMargins.backgroundType.format) {
            activeIdx = static_cast<int>(i);
        }
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(comboPattern), activeIdx);
    gtk_grid_attach(GTK_GRID(grid), makeAlignedLabel(_("Margin pattern:")), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), comboPattern, 1, row, 1, 1);
    row++;

    // Background color button
    GdkRGBA rgba = Util::rgb_to_GdkRGBA(initialMargins.backgroundColor);
    colorButton = gtk_color_button_new_with_rgba(&rgba);
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(colorButton), FALSE);
    gtk_grid_attach(GTK_GRID(grid), makeAlignedLabel(_("Margin color:")), 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), colorButton, 1, row, 1, 1);
    row++;

    // Separator line toggle
    checkSeparator = gtk_check_button_new_with_label(_("Draw separator line between PDF and margin"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(checkSeparator), initialMargins.drawSeparatorLine ? TRUE : FALSE);
    gtk_box_append(GTK_BOX(vbox), checkSeparator);

    // Apply scope toggle
    checkApplyAll = gtk_check_button_new_with_label(_("Apply to all PDF pages in document"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(checkApplyAll), FALSE);
    gtk_box_append(GTK_BOX(vbox), checkApplyAll);

    gtk_widget_show_all(contentArea);

    g_signal_connect(window.get(), "response",
                     G_CALLBACK(+[](GtkDialog*, int response, PdfMarginDialog* self) {
                         if (response == GTK_RESPONSE_DELETE_EVENT) {
                             return;
                         }
                         if (response == GTK_RESPONSE_OK && self->callback) {
                             const auto cfg = self->readConfigFromWidgets();
                             const bool applyAll =
                                     gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(self->checkApplyAll)) != FALSE;
                             self->callback(cfg, applyAll);
                         }
                         gtk_window_close(self->window.get());
                     }),
                     this);
}

void PdfMarginDialog::setMarginsMm(double leftMm, double rightMm, double bottomMm) {
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spinLeft), leftMm);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spinRight), rightMm);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spinBottom), bottomMm);
}

PdfMarginConfig PdfMarginDialog::readConfigFromWidgets() const {
    PdfMarginConfig cfg;
    cfg.left = gtk_spin_button_get_value(GTK_SPIN_BUTTON(spinLeft)) * PT_PER_MM;
    cfg.right = gtk_spin_button_get_value(GTK_SPIN_BUTTON(spinRight)) * PT_PER_MM;
    cfg.bottom = gtk_spin_button_get_value(GTK_SPIN_BUTTON(spinBottom)) * PT_PER_MM;

    int idx = gtk_combo_box_get_active(GTK_COMBO_BOX(comboPattern));
    if (idx >= 0 && static_cast<size_t>(idx) < PATTERN_ENTRIES.size()) {
        cfg.backgroundType = PageType{PATTERN_ENTRIES[static_cast<size_t>(idx)].format};
    } else {
        cfg.backgroundType = PageType{PageTypeFormat::Plain};
    }

    GdkRGBA rgba{};
    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(colorButton), &rgba);
    cfg.backgroundColor = Util::GdkRGBA_to_argb(rgba);
    cfg.drawSeparatorLine = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(checkSeparator)) != FALSE;
    return cfg.sanitized();
}

}  // namespace xoj::popup
