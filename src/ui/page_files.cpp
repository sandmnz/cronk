#include <chrono>
#include <optional>

#include "ui/pages.hpp"

namespace cronk::ui {

namespace {

bool is_container(const fs::path& p) { return p.extension() == kFileExtension; }

std::string ms_text(std::chrono::steady_clock::duration d) {
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(d).count();
    if (ms < 1000) return std::to_string(ms) + " ms";
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f s", ms / 1000.0);
    return buf;
}

void set_status(FileJob* j, const std::string& text, const char* css) {
    gtk_label_set_text(GTK_LABEL(j->status), text.c_str());
    for (const char* c : {"ok", "err", "dim"}) gtk_widget_remove_css_class(j->status, c);
    gtk_widget_add_css_class(j->status, css);
}

}  // namespace

FilesPage::FilesPage(AppState& state, Navigate go) : state_(state), go_(std::move(go)) {
    GtkWidget* page = vbox(14);
    gtk_box_append(GTK_BOX(page), page_header("Archivos", "Cifra o descifra archivos."));
    gtk_box_append(GTK_BOX(page), banner_.widget());
    gtk_box_append(GTK_BOX(page), mode_.widget());

    GtkWidget* key_card = card(8);
    key_caption_ = label("", "strong");
    keys_ = std::make_unique<KeySelector>(state_, false);
    gtk_box_append(GTK_BOX(key_card), key_caption_);
    gtk_box_append(GTK_BOX(key_card), keys_->widget());
    gtk_box_append(GTK_BOX(page), key_card);

    gtk_box_append(GTK_BOX(page), drop_.widget());

    list_card_ = card(0);
    list_ = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list_), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list_, "rows");
    gtk_box_append(GTK_BOX(list_card_), list_);
    gtk_widget_set_visible(list_card_, FALSE);
    gtk_box_append(GTK_BOX(page), list_card_);

    GtkWidget* dest = hbox(8);
    dest_label_ = label("", "dim");
    gtk_widget_set_hexpand(dest_label_, TRUE);
    gtk_widget_set_valign(dest_label_, GTK_ALIGN_CENTER);
    GtkWidget* change = button("Cambiar carpeta...", "folder-open-symbolic");
    GtkWidget* same = button("Misma carpeta");
    gtk_box_append(GTK_BOX(dest), dest_label_);
    gtk_box_append(GTK_BOX(dest), change);
    gtk_box_append(GTK_BOX(dest), same);
    gtk_box_append(GTK_BOX(page), dest);

    GtkWidget* actions = hbox(8);
    run_ = button("Cifrar archivos", "changes-prevent-symbolic", true);
    cancel_ = button("Cancelar", "process-stop-symbolic");
    clear_ = button("Vaciar lista", "edit-clear-all-symbolic");
    gtk_box_append(GTK_BOX(actions), run_);
    gtk_box_append(GTK_BOX(actions), cancel_);
    gtk_box_append(GTK_BOX(actions), spacer());
    gtk_box_append(GTK_BOX(actions), clear_);
    gtk_box_append(GTK_BOX(page), actions);

    root_ = page_scroller(page);

    mode_.on_changed([this](int) {
        update_mode();
        banner_.hide();
    });
    drop_.on_files([this](std::vector<fs::path> p) { add_files(std::move(p)); });
    on(run_, "clicked", [this] { start(); });
    on(cancel_, "clicked", [this] {
        cancel_flag_ = true;
        gtk_widget_set_sensitive(cancel_, FALSE);
    });
    on(clear_, "clicked", [this] {
        if (running_) return;
        jobs_.clear();
        gtk_list_box_remove_all(GTK_LIST_BOX(list_));
        gtk_widget_set_visible(list_card_, FALSE);
        banner_.hide();
        update_buttons();
    });
    on(change, "clicked", [this] {
        choose_folder(root_, "Carpeta donde guardar los resultados", [this](fs::path p) {
            state_.settings().output_dir = path_to_utf8(p);
            state_.save_settings();
        });
    });
    on(same, "clicked", [this] {
        state_.settings().output_dir.clear();
        state_.save_settings();
    });
    state_.settings_changed.connect([this] { update_destination(); });
    update_mode();
    update_destination();
    update_buttons();
}

FilesPage::~FilesPage() { shutdown(); }

void FilesPage::shutdown() {
    cancel_flag_ = true;
    if (worker_.joinable()) worker_.join();
}

void FilesPage::update_destination() {
    const std::string& d = state_.settings().output_dir;
    gtk_label_set_text(GTK_LABEL(dest_label_), d.empty() ? "Se guardan junto a cada archivo original."
                                                         : ("Se guardan en " + d).c_str());
}

void FilesPage::update_mode() {
    bool dec = decrypting();
    keys_->set_need_private(dec);
    gtk_label_set_text(GTK_LABEL(key_caption_),
                       dec ? "Con tu clave privada" : "Para (clave pública de quien los va a abrir)");
    GtkWidget* inner = gtk_button_get_child(GTK_BUTTON(run_));
    GtkWidget* img = gtk_widget_get_first_child(inner);
    gtk_image_set_from_icon_name(GTK_IMAGE(img), dec ? "changes-allow-symbolic" : "changes-prevent-symbolic");
    gtk_label_set_text(GTK_LABEL(gtk_widget_get_next_sibling(img)), dec ? "Descifrar archivos" : "Cifrar archivos");
}

void FilesPage::update_buttons() {
    bool waiting = false;
    for (const auto& j : jobs_) waiting |= j->state == FileJob::State::Waiting;
    gtk_widget_set_sensitive(run_, !running_ && waiting);
    gtk_widget_set_visible(cancel_, running_);
    gtk_widget_set_sensitive(cancel_, running_);
    gtk_widget_set_sensitive(clear_, !running_ && !jobs_.empty());
    gtk_widget_set_sensitive(mode_.widget(), !running_);
    gtk_widget_set_sensitive(keys_->widget(), !running_ && keys_->selected());
    gtk_widget_set_sensitive(drop_.widget(), !running_);
}

void FilesPage::add_files(std::vector<fs::path> paths) {
    if (running_) return;
    banner_.hide();
    bool all_containers = true, any_container = false;
    int added = 0;
    for (auto& p : paths) {
        std::error_code ec;
        if (!fs::is_regular_file(p, ec)) continue;  // carpetas y enlaces raros se ignoran
        bool dup = false;
        for (const auto& j : jobs_) dup |= j->path == p;
        if (dup) continue;
        auto job = std::make_unique<FileJob>();
        job->path = p;
        job->size = fs::file_size(p, ec);
        all_containers &= is_container(p);
        any_container |= is_container(p);

        GtkWidget* row = hbox(12);
        GtkWidget* icon = gtk_image_new_from_icon_name(is_container(p) ? "channel-secure-symbolic"
                                                                       : "text-x-generic-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(icon), 24);
        gtk_widget_set_valign(icon, GTK_ALIGN_CENTER);
        GtkWidget* info = vbox(4);
        gtk_widget_set_hexpand(info, TRUE);
        GtkWidget* name = label(path_to_utf8(p.filename()), "strong");
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_wrap(GTK_LABEL(name), FALSE);
        job->status = label(human_size(job->size), "dim");
        gtk_widget_add_css_class(job->status, "small");
        job->bar = gtk_progress_bar_new();
        gtk_box_append(GTK_BOX(info), name);
        gtk_box_append(GTK_BOX(info), job->status);
        gtk_box_append(GTK_BOX(info), job->bar);
        job->open = button("Mostrar", "folder-open-symbolic");
        gtk_widget_set_valign(job->open, GTK_ALIGN_CENTER);
        gtk_widget_set_visible(job->open, FALSE);
        FileJob* raw = job.get();
        on(job->open, "clicked", [this, raw] { open_in_system(root_, raw->result.parent_path()); });
        gtk_box_append(GTK_BOX(row), icon);
        gtk_box_append(GTK_BOX(row), info);
        gtk_box_append(GTK_BOX(row), job->open);
        gtk_list_box_append(GTK_LIST_BOX(list_), row);
        job->row = row;
        jobs_.push_back(std::move(job));
        ++added;
    }
    if (added == 0) {
        banner_.info("No se agregó nada: solo se aceptan archivos que no estén ya en la lista.");
        return;
    }
    gtk_widget_set_visible(list_card_, TRUE);
    // Elegir el modo según lo que soltaron.
    if (all_containers && !decrypting()) {
        mode_.select(1);
        update_mode();
        banner_.info("Son archivos .crnk: cambié a Descifrar.");
    } else if (!any_container && decrypting()) {
        mode_.select(0);
        update_mode();
        banner_.info("Ninguno es .crnk: cambié a Cifrar.");
    }
    update_buttons();
}

void FilesPage::start() {
    if (running_) return;
    banner_.hide();
    const KeyEntry* key = keys_->selected();
    if (!key) {
        banner_.error(decrypting() ? "Primero crea o importa tu clave privada en la página Claves."
                                   : "Primero agrega la clave pública del destinatario en la página Claves.");
        return;
    }
    bool dec = decrypting();
    std::optional<PublicKey> pub;
    std::optional<PrivateKey> priv;
    try {
        if (dec) priv = state_.load_private(*key);
        else pub = state_.load_public(*key);
    } catch (const std::exception& e) {
        banner_.error(e.what());
        return;
    }
    std::vector<FileJob*> todo;
    for (auto& j : jobs_)
        if (j->state == FileJob::State::Waiting) todo.push_back(j.get());
    if (todo.empty()) return;

    if (worker_.joinable()) worker_.join();
    running_ = true;
    cancel_flag_ = false;
    update_buttons();
    fs::path out_dir = state_.settings().output_dir.empty() ? fs::path() : path_from_utf8(state_.settings().output_dir);
    std::string key_label = key->label;

    worker_ = std::thread([this, todo, dec, pub, priv, out_dir, key_label] {
        Cryptor cryptor;
        for (FileJob* j : todo) {
            if (cancel_flag_) {
                run_on_main([j] {
                    j->state = FileJob::State::Cancelled;
                    set_status(j, "Cancelado", "dim");
                });
                continue;
            }
            run_on_main([j] {
                j->state = FileJob::State::Running;
                set_status(j, "Procesando...", "dim");
            });
            auto t0 = std::chrono::steady_clock::now();
            auto last = t0;
            ProgressFn progress = [j, &last](std::uint64_t done, std::uint64_t total) {
                auto now = std::chrono::steady_clock::now();
                if (now - last < std::chrono::milliseconds(60) && done < total) return;
                last = now;
                double frac = total ? static_cast<double>(done) / static_cast<double>(total) : 1.0;
                run_on_main([j, frac] { gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(j->bar), frac); });
            };
            CancelFn cancel = [this] { return cancel_flag_.load(); };

            HistoryEntry h;
            h.when = AppState::now_text();
            h.operation = dec ? "Descifrar" : "Cifrar";
            h.kind = "Archivo";
            h.item = path_to_utf8(j->path.filename());
            h.key = key_label;
            h.size = human_size(j->size);
            FileJob::State end = FileJob::State::Done;
            std::string message;
            fs::path result;
            try {
                fs::path dir = out_dir.empty() ? j->path.parent_path() : out_dir;
                if (dec) {
                    result = cryptor.decrypt_file(*priv, j->path, dir, progress, cancel);
                } else {
                    fs::path name = j->path.filename();
                    name += kFileExtension;
                    result = unique_path(dir / name);
                    cryptor.encrypt_file(*pub, j->path, result, progress, cancel);
                }
                message = "Listo";
                h.result = "Listo";
            } catch (const CancelledError&) {
                end = FileJob::State::Cancelled;
                message = "Cancelado";
                h.ok = false;
                h.result = "Cancelado";
            } catch (const std::exception& e) {
                end = FileJob::State::Failed;
                message = e.what();
                h.ok = false;
                h.result = e.what();
            }
            h.duration = ms_text(std::chrono::steady_clock::now() - t0);
            run_on_main([this, j, end, message, result, h = std::move(h)]() mutable {
                j->state = end;
                j->result = result;
                gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(j->bar), end == FileJob::State::Done ? 1.0 : 0.0);
                gtk_widget_add_css_class(j->bar, end == FileJob::State::Done ? "ok" : "err");
                set_status(j, message,
                           end == FileJob::State::Done ? "ok" : (end == FileJob::State::Failed ? "err" : "dim"));
                gtk_widget_set_visible(j->open, end == FileJob::State::Done);
                state_.add_history(std::move(h));
            });
        }
        run_on_main([this] { finish(); });
    });
}

void FilesPage::finish() {
    if (worker_.joinable()) worker_.join();
    running_ = false;
    int ok = 0, failed = 0, cancelled = 0;
    for (const auto& j : jobs_) {
        ok += j->state == FileJob::State::Done;
        failed += j->state == FileJob::State::Failed;
        cancelled += j->state == FileJob::State::Cancelled;
    }
    std::string msg = std::to_string(ok) + (ok == 1 ? " archivo listo" : " archivos listos");
    if (failed) msg += ", " + std::to_string(failed) + " con error";
    if (cancelled) msg += ", " + std::to_string(cancelled) + " cancelados";
    msg += ".";
    if (failed) banner_.error(msg + " Revisa el mensaje de cada archivo.");
    else if (cancelled) banner_.info(msg);
    else banner_.success(msg);
    update_buttons();
}

}  // namespace cronk::ui
