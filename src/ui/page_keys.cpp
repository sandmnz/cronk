#include <fstream>
#include <iterator>

#include "ui/pages.hpp"

namespace cronk::ui {

namespace {

std::string read_small_file(const fs::path& p) {
    std::error_code ec;
    if (fs::file_size(p, ec) > 64 * 1024) throw CryptoError("Ese archivo es demasiado grande para ser una clave.");
    std::ifstream in(p, std::ios::binary);
    if (!in) throw CryptoError("No se pudo abrir " + path_to_utf8(p));
    return {std::istreambuf_iterator<char>(in), {}};
}

void write_text(const fs::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) throw CryptoError("No se pudo escribir " + path_to_utf8(p));
    out << text;
}

}  // namespace

KeysPage::KeysPage(AppState& state, Navigate go) : state_(state), go_(std::move(go)) {
    GtkWidget* page = vbox(14);
    gtk_box_append(GTK_BOX(page),
                   page_header("Claves", "Crea tus claves o agrega las de otras personas."));
    gtk_box_append(GTK_BOX(page), banner_.widget());

    // Generar
    gtk_box_append(GTK_BOX(page), section_title("Crear un par de claves"));
    GtkWidget* gen = card(10);
    GtkWidget* row = hbox(8);
    name_ = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(name_), "Tu nombre (por ejemplo, ana)");
    gtk_widget_set_hexpand(name_, TRUE);
    gtk_accessible_update_property(GTK_ACCESSIBLE(name_), GTK_ACCESSIBLE_PROPERTY_LABEL, "Nombre de la clave", -1);
    std::vector<const char*> names;
    for (auto n = builtin_profile_names(); *n; ++n) names.push_back(*n);
    names.push_back(nullptr);
    profile_ = gtk_drop_down_new_from_strings(names.data());
    gtk_widget_set_tooltip_text(profile_, "Tamaño del primo p");
    GtkWidget* create = button("Crear claves", "list-add-symbolic", true);
    gtk_box_append(GTK_BOX(row), name_);
    gtk_box_append(GTK_BOX(row), profile_);
    gtk_box_append(GTK_BOX(row), create);
    gtk_box_append(GTK_BOX(gen), row);
    GtkWidget* profile_help = label("", "dim");
    gtk_widget_add_css_class(profile_help, "small");
    gtk_box_append(GTK_BOX(gen), profile_help);
    gtk_box_append(GTK_BOX(page), gen);

    auto sync_profile = [this, profile_help, names] {
        const std::string& want = state_.settings().profile;
        for (std::size_t i = 0; names[i]; ++i)
            if (want == names[i]) gtk_drop_down_set_selected(GTK_DROP_DOWN(profile_), static_cast<guint>(i));
        guint sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(profile_));
        gtk_label_set_text(GTK_LABEL(profile_help), profile_description(names[sel]).c_str());
    };
    sync_profile();
    on(profile_, "notify::selected", [profile_help, names, this] {
        guint sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(profile_));
        gtk_label_set_text(GTK_LABEL(profile_help), profile_description(names[sel]).c_str());
    });
    state_.settings_changed.connect(sync_profile);
    on(create, "clicked", [this] { generate(); });
    on(name_, "activate", [this] { generate(); });

    // Importar
    gtk_box_append(GTK_BOX(page), section_title("Agregar la clave de otra persona"));
    GtkWidget* imp = card(10);
    gtk_box_append(GTK_BOX(imp), label("Importa su archivo .pub o pega su clave.",
                                       "dim"));
    GtkWidget* imp_row = hbox(8);
    GtkWidget* from_file = button("Importar archivo...", "document-open-symbolic");
    GtkWidget* from_clip = button("Pegar del portapapeles", "edit-paste-symbolic");
    gtk_box_append(GTK_BOX(imp_row), from_file);
    gtk_box_append(GTK_BOX(imp_row), from_clip);
    gtk_box_append(GTK_BOX(imp), imp_row);
    gtk_box_append(GTK_BOX(page), imp);
    on(from_file, "clicked", [this] {
        choose_file(root_, "Importar clave de Cronk", [this](fs::path p) {
            try {
                import_text(read_small_file(p));
            } catch (const std::exception& e) {
                banner_.error(e.what());
            }
        });
    });
    on(from_clip, "clicked", [this] { read_clipboard(root_, [this](std::string t) { import_text(t); }); });

    // Lista
    GtkWidget* list_head = hbox(8);
    GtkWidget* list_title = section_title("Mis claves");
    gtk_box_append(GTK_BOX(list_head), list_title);
    gtk_box_append(GTK_BOX(list_head), spacer());
    GtkWidget* open_dir = button("Abrir carpeta", "folder-open-symbolic");
    gtk_widget_add_css_class(open_dir, "flat");
    gtk_box_append(GTK_BOX(list_head), open_dir);
    on(open_dir, "clicked", [this] { open_in_system(root_, state_.keys_dir()); });
    gtk_box_append(GTK_BOX(page), list_head);
    GtkWidget* list_card = card(0);
    empty_ = label("Todavía no hay claves. Crea la tuya arriba.", "dim", 0.5f);
    gtk_widget_set_margin_top(empty_, 12);
    gtk_widget_set_margin_bottom(empty_, 12);
    list_ = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list_), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list_, "rows");
    gtk_box_append(GTK_BOX(list_card), empty_);
    gtk_box_append(GTK_BOX(list_card), list_);
    gtk_box_append(GTK_BOX(page), list_card);

    root_ = page_scroller(page);
    state_.keys_changed.connect([this] { refresh(); });
    refresh();
}

void KeysPage::generate() {
    banner_.hide();
    std::string name = gtk_editable_get_text(GTK_EDITABLE(name_));
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (name.empty()) {
        banner_.error("Escribe un nombre para la clave (el tuyo, por ejemplo).");
        gtk_widget_grab_focus(name_);
        return;
    }
    guint sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(profile_));
    std::string profile = builtin_profile_names()[sel];
    try {
        KeyEntry e = state_.generate_key(name, profile);
        gtk_editable_set_text(GTK_EDITABLE(name_), "");
        banner_.success("Claves creadas para \"" + e.label + "\". Huella " + e.fingerprint +
                        ". Exporta la pública y compártela.");
    } catch (const std::exception& ex) {
        banner_.error(ex.what());
    }
}

void KeysPage::import_text(const std::string& text) {
    banner_.hide();
    try {
        KeyEntry e = state_.import_key(text);
        banner_.success("Clave de \"" + e.label + "\" agregada. Huella " + e.fingerprint +
                        ": compruébala con su dueño por otro medio.");
    } catch (const std::exception& ex) {
        banner_.error(ex.what());
    }
}

void KeysPage::refresh() {
    gtk_list_box_remove_all(GTK_LIST_BOX(list_));
    const auto& keys = state_.keys();
    gtk_widget_set_visible(empty_, keys.empty());
    gtk_widget_set_visible(list_, !keys.empty());
    for (const KeyEntry& k : keys) {
        KeyEntry entry = k;  // copia: la lista del estado se rehace al importar o borrar
        GtkWidget* row = hbox(12);
        GtkWidget* icon = gtk_image_new_from_icon_name(k.has_private() ? "dialog-password-symbolic"
                                                                       : "avatar-default-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(icon), 24);
        gtk_widget_set_valign(icon, GTK_ALIGN_CENTER);
        if (k.has_private()) gtk_widget_add_css_class(icon, "accent-text");
        GtkWidget* info = vbox(3);
        gtk_widget_set_hexpand(info, TRUE);
        GtkWidget* title = hbox(8);
        gtk_box_append(GTK_BOX(title), caption(k.label));
        GtkWidget* kind = caption(k.has_private() ? "tuya (pública + privada)" : "solo pública", "dim");
        gtk_widget_add_css_class(kind, "small");
        gtk_box_append(GTK_BOX(title), kind);
        gtk_box_append(GTK_BOX(info), title);
        GtkWidget* fp = label("Huella " + k.fingerprint, "mono");
        gtk_widget_add_css_class(fp, "dim");
        gtk_label_set_selectable(GTK_LABEL(fp), TRUE);
        gtk_box_append(GTK_BOX(info), fp);

        GtkWidget* copy = gtk_button_new_from_icon_name("edit-copy-symbolic");
        gtk_widget_set_tooltip_text(copy, "Copiar la clave pública como texto");
        GtkWidget* exp = gtk_button_new_from_icon_name("document-save-symbolic");
        gtk_widget_set_tooltip_text(exp, "Exportar la clave pública (.pub)");
        GtkWidget* del = gtk_button_new_from_icon_name("user-trash-symbolic");
        gtk_widget_set_tooltip_text(del, "Eliminar");
        gtk_widget_add_css_class(del, "danger-text");
        for (GtkWidget* b : {copy, exp, del}) {
            gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
            gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                           gtk_widget_get_tooltip_text(b), -1);
        }

        on(copy, "clicked", [this, entry] {
            try {
                copy_to_clipboard(root_, state_.load_public(entry).serialize());
                banner_.success("Clave pública de \"" + entry.label + "\" copiada.");
            } catch (const std::exception& e) {
                banner_.error(e.what());
            }
        });
        on(exp, "clicked", [this, entry] {
            choose_save(root_, "Exportar clave pública", entry.label + ".pub", [this, entry](fs::path p) {
                try {
                    write_text(p, state_.load_public(entry).serialize());
                    banner_.success("Clave pública guardada en " + path_to_utf8(p));
                } catch (const std::exception& e) {
                    banner_.error(e.what());
                }
            });
        });
        on(del, "clicked", [this, entry] {
            std::string detail = entry.has_private()
                                     ? "Se borra también la clave privada. Lo que te hayan cifrado con esta clave "
                                       "ya no se podrá descifrar nunca, salvo que tengas una copia."
                                     : "Podrás volver a importarla si la otra persona te la envía de nuevo.";
            confirm(root_, "¿Eliminar la clave \"" + entry.label + "\"?", detail, "Eliminar", [this, entry] {
                state_.remove_key(entry);
                banner_.info("Clave \"" + entry.label + "\" eliminada.");
            });
        });

        gtk_box_append(GTK_BOX(row), icon);
        gtk_box_append(GTK_BOX(row), info);
        gtk_box_append(GTK_BOX(row), copy);
        gtk_box_append(GTK_BOX(row), exp);
        if (k.has_private()) {
            GtkWidget* backup = gtk_button_new_from_icon_name("drive-harddisk-symbolic");
            gtk_widget_set_tooltip_text(backup, "Guardar una copia de la clave privada");
            gtk_widget_set_valign(backup, GTK_ALIGN_CENTER);
            on(backup, "clicked", [this, entry] {
                choose_save(root_, "Copia de seguridad de la clave privada", entry.label + ".priv",
                            [this, entry](fs::path p) {
                                try {
                                    write_text(p, state_.load_private(entry).serialize());
#ifndef _WIN32
                                    fs::permissions(p, fs::perms::owner_read | fs::perms::owner_write);
#endif
                                    banner_.success("Copia guardada. No la compartas con nadie.");
                                } catch (const std::exception& e) {
                                    banner_.error(e.what());
                                }
                            });
            });
            gtk_box_append(GTK_BOX(row), backup);
        }
        gtk_box_append(GTK_BOX(row), del);
        gtk_list_box_append(GTK_LIST_BOX(list_), row);
    }
}

}  // namespace cronk::ui
