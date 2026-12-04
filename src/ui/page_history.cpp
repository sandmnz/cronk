#include "ui/pages.hpp"

namespace cronk::ui {

HistoryPage::HistoryPage(AppState& state, Navigate) : state_(state) {
    GtkWidget* page = vbox(14);
    GtkWidget* head = hbox(8);
    GtkWidget* titles = page_header("Historial", "Operaciones recientes. No guarda el contenido.");
    gtk_widget_set_hexpand(titles, TRUE);
    clear_ = button("Borrar historial", "user-trash-symbolic");
    gtk_widget_set_valign(clear_, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(head), titles);
    gtk_box_append(GTK_BOX(head), clear_);
    gtk_box_append(GTK_BOX(page), head);

    empty_ = label("", "dim", 0.5f);
    gtk_widget_set_margin_top(empty_, 24);
    gtk_box_append(GTK_BOX(page), empty_);
    list_card_ = card(0);
    list_ = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list_), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list_, "rows");
    gtk_box_append(GTK_BOX(list_card_), list_);
    gtk_box_append(GTK_BOX(page), list_card_);
    root_ = page_scroller(page);

    on(clear_, "clicked", [this] {
        confirm(root_, "¿Borrar todo el historial?", "No afecta a tus claves ni a los archivos.", "Borrar",
                [this] { state_.clear_history(); });
    });
    state_.history_changed.connect([this] { refresh(); });
    state_.settings_changed.connect([this] { refresh(); });
    refresh();
}

void HistoryPage::refresh() {
    gtk_list_box_remove_all(GTK_LIST_BOX(list_));
    const auto& h = state_.history();
    bool empty = h.empty();
    gtk_label_set_text(GTK_LABEL(empty_), state_.settings().history
                                              ? "Aún no hay operaciones registradas."
                                              : "El historial está desactivado en Ajustes.");
    gtk_widget_set_visible(empty_, empty);
    gtk_widget_set_visible(list_card_, !empty);
    gtk_widget_set_sensitive(clear_, !empty);
    for (auto it = h.rbegin(); it != h.rend(); ++it) {
        const HistoryEntry& e = *it;
        GtkWidget* row = hbox(12);
        GtkWidget* icon = gtk_image_new_from_icon_name(
            !e.ok ? "dialog-error-symbolic"
                  : (e.operation == "Cifrar" ? "changes-prevent-symbolic" : "changes-allow-symbolic"));
        gtk_widget_add_css_class(icon, e.ok ? "accent-text" : "err");
        gtk_widget_set_valign(icon, GTK_ALIGN_CENTER);
        GtkWidget* info = vbox(3);
        gtk_widget_set_hexpand(info, TRUE);
        GtkWidget* top = hbox(8);
        GtkWidget* item = label(e.item, "strong");
        gtk_label_set_ellipsize(GTK_LABEL(item), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_wrap(GTK_LABEL(item), FALSE);
        gtk_box_append(GTK_BOX(top), item);
        gtk_box_append(GTK_BOX(top), caption(e.operation + " " + e.kind, "dim"));
        gtk_box_append(GTK_BOX(info), top);
        std::string detail = e.when + " - " + e.key;
        GtkWidget* d = label(detail, "dim");
        gtk_widget_add_css_class(d, "small");
        gtk_box_append(GTK_BOX(info), d);
        if (!e.ok) {
            GtkWidget* err = label(e.result, "err");
            gtk_widget_add_css_class(err, "small");
            gtk_box_append(GTK_BOX(info), err);
        }
        gtk_box_append(GTK_BOX(row), icon);
        gtk_box_append(GTK_BOX(row), info);
        gtk_list_box_append(GTK_LIST_BOX(list_), row);
    }
}

}  // namespace cronk::ui
