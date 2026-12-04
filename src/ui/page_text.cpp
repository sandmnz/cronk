#include <chrono>

#include "ui/pages.hpp"

namespace cronk::ui {

namespace {

std::string trim(std::string s) {
    auto issp = [](char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; };
    while (!s.empty() && issp(s.back())) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && issp(s[i])) ++i;
    return s.substr(i);
}

std::string ms_text(std::chrono::steady_clock::duration d) {
    return std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(d).count()) + " ms";
}

}  // namespace

TextPage::TextPage(AppState& state, Navigate go) : state_(state), go_(std::move(go)) {
    GtkWidget* page = vbox(14);
    gtk_box_append(GTK_BOX(page), page_header("Texto", "Cifra o descifra un mensaje."));
    gtk_box_append(GTK_BOX(page), banner_.widget());
    gtk_box_append(GTK_BOX(page), mode_.widget());

    // Clave
    GtkWidget* key_card = card(8);
    key_caption_ = label("", "strong");
    keys_ = std::make_unique<KeySelector>(state_, false);
    gtk_box_append(GTK_BOX(key_card), key_caption_);
    gtk_box_append(GTK_BOX(key_card), keys_->widget());
    gtk_box_append(GTK_BOX(page), key_card);

    // Entrada
    GtkWidget* in_card = card(8);
    GtkWidget* in_head = hbox(8);
    input_caption_ = caption("Texto cifrado (CRONK1:...)");
    gtk_widget_set_valign(input_caption_, GTK_ALIGN_CENTER);
    GtkWidget* paste = button("Pegar", "edit-paste-symbolic");
    GtkWidget* clear = button("Limpiar", "edit-clear-symbolic");
    gtk_box_append(GTK_BOX(in_head), input_caption_);
    gtk_box_append(GTK_BOX(in_head), spacer());
    gtk_box_append(GTK_BOX(in_head), paste);
    gtk_box_append(GTK_BOX(in_head), clear);
    gtk_box_append(GTK_BOX(in_card), in_head);
    gtk_box_append(GTK_BOX(in_card), text_field(&input_, false, true, 170));
    gtk_box_append(GTK_BOX(page), in_card);

    // Acciones
    GtkWidget* actions = hbox(8);
    run_ = button("Cifrar", "changes-prevent-symbolic", true);
    to_process_ = button("Ver el proceso", "view-list-bullet-symbolic");
    gtk_widget_set_sensitive(to_process_, FALSE);
    gtk_box_append(GTK_BOX(actions), run_);
    gtk_box_append(GTK_BOX(actions), to_process_);
    gtk_box_append(GTK_BOX(page), actions);

    // Resultado
    GtkWidget* out_card = card(8);
    GtkWidget* out_head = hbox(8);
    GtkWidget* out_caption = caption("Resultado");
    gtk_widget_set_valign(out_caption, GTK_ALIGN_CENTER);
    GtkWidget* copy = button("Copiar", "edit-copy-symbolic");
    gtk_box_append(GTK_BOX(out_head), out_caption);
    gtk_box_append(GTK_BOX(out_head), spacer());
    gtk_box_append(GTK_BOX(out_head), copy);
    gtk_box_append(GTK_BOX(out_card), out_head);
    gtk_box_append(GTK_BOX(out_card), text_field(&output_, true, false, 130));
    gtk_box_append(GTK_BOX(page), out_card);

    root_ = page_scroller(page);

    mode_.on_changed([this](int) {
        update_mode();
        banner_.hide();
    });
    on(run_, "clicked", [this] { run(); });
    on(to_process_, "clicked", [this] { go_("proceso"); });
    on(copy, "clicked", [this] {
        std::string out = text_of(output_);
        if (out.empty()) return;
        copy_to_clipboard(root_, out);
        banner_.success("Resultado copiado al portapapeles.");
    });
    on(paste, "clicked", [this] { read_clipboard(root_, [this](std::string t) { set_text(input_, t); }); });
    on(clear, "clicked", [this] {
        set_text(input_, "");
        set_text(output_, "");
        banner_.hide();
    });
    // Si pegan un texto cifrado estando en Cifrar, se pasa solo a Descifrar.
    on(gtk_text_view_get_buffer(input_), "changed", [this] {
        if (!decrypting() && Cryptor::looks_encrypted(trim(text_of(input_)))) {
            mode_.select(1);
            update_mode();
            banner_.info("Parece un texto cifrado de Cronk: cambié a Descifrar.");
        }
    });
    update_mode();
}

void TextPage::update_mode() {
    bool dec = decrypting();
    keys_->set_need_private(dec);
    gtk_label_set_text(GTK_LABEL(key_caption_),
                       dec ? "Con tu clave privada" : "Para (clave pública de quien lo va a leer)");
    gtk_label_set_text(GTK_LABEL(input_caption_), dec ? "Texto cifrado (CRONK1:...)" : "Mensaje");
    gtk_widget_remove_css_class(GTK_WIDGET(input_), "mono");
    if (dec) gtk_widget_add_css_class(GTK_WIDGET(input_), "mono");
    GtkWidget* inner = gtk_button_get_child(GTK_BUTTON(run_));
    GtkWidget* img = gtk_widget_get_first_child(inner);
    gtk_image_set_from_icon_name(GTK_IMAGE(img), dec ? "changes-allow-symbolic" : "changes-prevent-symbolic");
    gtk_label_set_text(GTK_LABEL(gtk_widget_get_next_sibling(img)), dec ? "Descifrar" : "Cifrar");
}

void TextPage::run() {
    banner_.hide();
    const KeyEntry* key = keys_->selected();
    if (!key) {
        banner_.error(decrypting() ? "Primero crea o importa tu clave privada en la página Claves."
                                   : "Primero agrega la clave pública del destinatario en la página Claves.");
        return;
    }
    std::string input = text_of(input_);
    if (decrypting()) input = trim(input);
    if (input.empty()) {
        banner_.error(decrypting() ? "Pega el texto cifrado." : "Escribe el mensaje que quieres cifrar.");
        return;
    }

    HistoryEntry h;
    h.when = AppState::now_text();
    h.operation = decrypting() ? "Descifrar" : "Cifrar";
    h.kind = "Texto";
    h.key = key->label;
    auto t0 = std::chrono::steady_clock::now();
    Trace trace;
    try {
        Cryptor cryptor;
        std::string out;
        if (decrypting()) {
            out = cryptor.decrypt_text(state_.load_private(*key), input, &trace);
            h.item = "Texto (" + std::to_string(out.size()) + " bytes)";
            h.size = human_size(out.size());
        } else {
            out = cryptor.encrypt_text(state_.load_public(*key), input, &trace);
            h.item = "Texto (" + std::to_string(input.size()) + " bytes)";
            h.size = human_size(input.size());
        }
        set_text(output_, out);
        h.duration = ms_text(std::chrono::steady_clock::now() - t0);
        h.result = "Listo";
        state_.set_trace(std::string(decrypting() ? "Descifrado" : "Cifrado") + " de texto con \"" + key->label + "\"",
                         std::move(trace));
        gtk_widget_set_sensitive(to_process_, TRUE);
        banner_.success(decrypting() ? "Mensaje descifrado: la etiqueta de integridad es correcta."
                                     : "Mensaje cifrado. Cópialo y envíalo; solo \"" + key->label +
                                           "\" puede descifrarlo.");
    } catch (const std::exception& e) {
        set_text(output_, "");
        h.ok = false;
        h.duration = ms_text(std::chrono::steady_clock::now() - t0);
        h.result = e.what();
        if (h.item.empty()) h.item = "Texto (" + std::to_string(input.size()) + " bytes)";
        banner_.error(e.what());
    }
    state_.add_history(std::move(h));
}

}  // namespace cronk::ui
