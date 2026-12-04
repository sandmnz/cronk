#include "core/round_engine.hpp"
#include "ui/pages.hpp"

namespace cronk::ui {

namespace {

// Fila de lista agrupada: título y ayuda a la izquierda, control a la derecha.
GtkWidget* setting_row(const std::string& title, const std::string& help, GtkWidget* control) {
    GtkWidget* row = hbox(12);
    GtkWidget* text = vbox(2);
    gtk_widget_set_hexpand(text, TRUE);
    gtk_box_append(GTK_BOX(text), label(title));
    if (!help.empty()) {
        GtkWidget* h = label(help, "dim");
        gtk_widget_add_css_class(h, "small");
        gtk_box_append(GTK_BOX(text), h);
    }
    gtk_widget_set_valign(control, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(row), text);
    gtk_box_append(GTK_BOX(row), control);
    gtk_accessible_update_property(GTK_ACCESSIBLE(control), GTK_ACCESSIBLE_PROPERTY_LABEL, title.c_str(), -1);
    return row;
}

GtkWidget* grouped(std::initializer_list<GtkWidget*> rows) {
    GtkWidget* c = card(0);
    GtkWidget* list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "rows");
    for (GtkWidget* r : rows) gtk_list_box_append(GTK_LIST_BOX(list), r);
    gtk_box_append(GTK_BOX(c), list);
    return c;
}

}  // namespace

SettingsPage::SettingsPage(AppState& state, Theme& theme, Navigate) : state_(state), theme_(theme) {
    GtkWidget* page = vbox(14);
    gtk_box_append(GTK_BOX(page), page_header("Ajustes", ""));

    // Apariencia
    const char* themes[] = {"Como el sistema", "Claro", "Oscuro", nullptr};
    GtkWidget* theme_dd = gtk_drop_down_new_from_strings(themes);
    const std::string& t = state_.settings().theme;
    gtk_drop_down_set_selected(GTK_DROP_DOWN(theme_dd), t == "claro" ? 1 : t == "oscuro" ? 2 : 0);
    on(theme_dd, "notify::selected", [this, theme_dd] {
        static const char* ids[] = {"sistema", "claro", "oscuro"};
        state_.settings().theme = ids[gtk_drop_down_get_selected(GTK_DROP_DOWN(theme_dd))];
        state_.save_settings();
        theme_.set_mode(state_.settings().theme);
    });
    gtk_box_append(GTK_BOX(page), section_title("Apariencia"));
    gtk_box_append(GTK_BOX(page), grouped({setting_row("Tema", "Claro, oscuro o igual que el sistema.", theme_dd)}));

    // Claves
    std::vector<const char*> names;
    for (auto n = builtin_profile_names(); *n; ++n) names.push_back(*n);
    names.push_back(nullptr);
    GtkWidget* profile_dd = gtk_drop_down_new_from_strings(names.data());
    for (std::size_t i = 0; names[i]; ++i)
        if (state_.settings().profile == names[i]) gtk_drop_down_set_selected(GTK_DROP_DOWN(profile_dd), static_cast<guint>(i));
    GtkWidget* profile_help = label(profile_description(state_.settings().profile), "dim");
    gtk_widget_add_css_class(profile_help, "small");
    on(profile_dd, "notify::selected", [this, profile_dd, names, profile_help] {
        state_.settings().profile = names[gtk_drop_down_get_selected(GTK_DROP_DOWN(profile_dd))];
        gtk_label_set_text(GTK_LABEL(profile_help), profile_description(state_.settings().profile).c_str());
        state_.save_settings();
    });
    GtkWidget* open_keys = button("Abrir", "folder-open-symbolic");
    on(open_keys, "clicked", [this] { open_in_system(root_, state_.keys_dir()); });
    gtk_box_append(GTK_BOX(page), section_title("Claves"));
    GtkWidget* prof_row = vbox(4);
    gtk_box_append(GTK_BOX(prof_row),
                   setting_row("Perfil para claves nuevas",
                               "Tamaño del primo p.",
                               profile_dd));
    gtk_box_append(GTK_BOX(prof_row), profile_help);
    gtk_box_append(GTK_BOX(page),
                   grouped({prof_row, setting_row("Carpeta de claves", path_to_utf8(state_.keys_dir()), open_keys)}));

    // Privacidad
    GtkWidget* hist = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(hist), state_.settings().history);
    on(hist, "notify::active", [this, hist] {
        state_.settings().history = gtk_switch_get_active(GTK_SWITCH(hist));
        state_.save_settings();
    });
    gtk_box_append(GTK_BOX(page), section_title("Privacidad"));
    gtk_box_append(GTK_BOX(page),
                   grouped({setting_row("Guardar historial",
                                        "Nunca guarda el contenido.", hist)}));

    // Acerca de
    const RoundEngine& eng = RoundEngine::cronk();
    auto info_row = [](const std::string& k, const std::string& v) {
        GtkWidget* r = hbox(12);
        GtkWidget* key = label(k, "dim");
        gtk_widget_set_size_request(key, 170, -1);
        GtkWidget* val = label(v, "mono");
        gtk_label_set_selectable(GTK_LABEL(val), TRUE);
        gtk_widget_set_hexpand(val, TRUE);
        gtk_box_append(GTK_BOX(r), key);
        gtk_box_append(GTK_BOX(r), val);
        return r;
    };
    gtk_box_append(GTK_BOX(page), section_title("Acerca de Cronk"));
    gtk_box_append(GTK_BOX(page),
                   grouped({info_row("Versión", CRONK_VERSION),
                            info_row("Parte asimétrica", "matrices 2x2 módulo p (Diffie-Hellman en un grupo de matrices)"),
                            info_row("Bloque", "128 bits, " + std::to_string(eng.rounds()) + " rondas"),
                            info_row("S-box propia", eng.sbox().to_string()),
                            info_row("Matriz H", "128x128 sobre GF(2), peso mínimo de columna " +
                                                     std::to_string(eng.h().min_column_weight())),
                            info_row("Modo", "CBC con IV aleatorio + CBC-MAC (se verifica antes de descifrar)"),
                            info_row("Dependencias", "GTK 4 (interfaz), GMP (números grandes)")}));
    root_ = page_scroller(page);
}

}  // namespace cronk::ui
