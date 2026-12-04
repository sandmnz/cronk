#include "ui/widgets.hpp"

#include <cstdio>
#include <memory>

namespace cronk::ui {

namespace {

struct Thunk {
    std::function<void()> fn;
};

void thunk_call(gpointer data) { static_cast<Thunk*>(data)->fn(); }
void thunk_free(gpointer data, GClosure*) { delete static_cast<Thunk*>(data); }

template <typename T>
std::unique_ptr<T> take(gpointer p) {
    return std::unique_ptr<T>(static_cast<T*>(p));
}

std::vector<fs::path> paths_of(GListModel* files) {
    std::vector<fs::path> out;
    guint n = g_list_model_get_n_items(files);
    for (guint i = 0; i < n; ++i) {
        GFile* f = G_FILE(g_list_model_get_item(files, i));
        if (char* p = g_file_get_path(f)) {
            out.push_back(path_from_utf8(p));
            g_free(p);
        }
        g_object_unref(f);
    }
    return out;
}

}  // namespace

void on(gpointer instance, const char* signal, std::function<void()> fn) {
    g_signal_connect_data(instance, signal, G_CALLBACK(thunk_call), new Thunk{std::move(fn)},
                          thunk_free, G_CONNECT_SWAPPED);
}

void run_on_main(std::function<void()> fn) {
    g_idle_add_full(
        G_PRIORITY_DEFAULT,
        [](gpointer d) -> gboolean {
            static_cast<Thunk*>(d)->fn();
            return G_SOURCE_REMOVE;
        },
        new Thunk{std::move(fn)}, [](gpointer d) { delete static_cast<Thunk*>(d); });
}

GtkWidget* label(const std::string& text, const char* css_class, float xalign) {
    GtkWidget* l = gtk_label_new(text.c_str());
    gtk_label_set_xalign(GTK_LABEL(l), xalign);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    if (css_class) gtk_widget_add_css_class(l, css_class);
    return l;
}

GtkWidget* caption(const std::string& text, const char* css_class) {
    GtkWidget* l = label(text, css_class);
    gtk_label_set_wrap(GTK_LABEL(l), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_width_chars(GTK_LABEL(l), static_cast<int>(g_utf8_strlen(text.c_str(), -1)));
    return l;
}

GtkWidget* page_header(const std::string& title, const std::string& subtitle) {
    GtkWidget* box = vbox(4);
    gtk_box_append(GTK_BOX(box), label(title, "page-title"));
    if (!subtitle.empty()) gtk_box_append(GTK_BOX(box), label(subtitle, "dim"));
    gtk_widget_set_margin_bottom(box, 8);
    return box;
}

GtkWidget* section_title(const std::string& text) { return label(text, "section-title"); }

GtkWidget* card(int spacing) {
    GtkWidget* c = vbox(spacing);
    gtk_widget_add_css_class(c, "card");
    return c;
}

GtkWidget* hbox(int spacing) { return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing); }
GtkWidget* vbox(int spacing) { return gtk_box_new(GTK_ORIENTATION_VERTICAL, spacing); }

GtkWidget* button(const std::string& text, const char* icon, bool primary) {
    GtkWidget* b = gtk_button_new();
    GtkWidget* inner = hbox(6);
    if (icon) gtk_box_append(GTK_BOX(inner), gtk_image_new_from_icon_name(icon));
    gtk_box_append(GTK_BOX(inner), gtk_label_new(text.c_str()));
    gtk_widget_set_halign(inner, GTK_ALIGN_CENTER);
    gtk_button_set_child(GTK_BUTTON(b), inner);
    if (primary) gtk_widget_add_css_class(b, "primary");
    return b;
}

GtkWidget* spacer() {
    GtkWidget* s = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(s, TRUE);
    return s;
}

GtkWidget* page_scroller(GtkWidget* page) {
    gtk_widget_add_css_class(page, "page");
    GtkWidget* clamp = vbox(0);
    gtk_widget_set_size_request(page, 560, -1);
    gtk_widget_set_hexpand(page, TRUE);
    gtk_box_append(GTK_BOX(clamp), page);
    GtkWidget* sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), clamp);
    gtk_widget_set_vexpand(sw, TRUE);
    gtk_widget_set_hexpand(sw, TRUE);
    return sw;
}

GtkWidget* text_field(GtkTextView** view_out, bool monospace, bool editable, int min_height) {
    GtkWidget* view = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view), editable);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(view), editable);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view), 10);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(view), 10);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(view), 8);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(view), 8);
    if (monospace) gtk_widget_add_css_class(view, "mono");
    GtkWidget* sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), view);
    gtk_widget_set_size_request(sw, -1, min_height);
    gtk_widget_add_css_class(sw, "field");
    *view_out = GTK_TEXT_VIEW(view);
    return sw;
}

std::string text_of(GtkTextView* view) {
    GtkTextBuffer* buf = gtk_text_view_get_buffer(view);
    GtkTextIter a, b;
    gtk_text_buffer_get_bounds(buf, &a, &b);
    gchar* s = gtk_text_buffer_get_text(buf, &a, &b, FALSE);
    std::string out = s;
    g_free(s);
    return out;
}

void set_text(GtkTextView* view, const std::string& text) {
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(view), text.c_str(), static_cast<int>(text.size()));
}

void copy_to_clipboard(GtkWidget* any, const std::string& text) {
    gdk_clipboard_set_text(gtk_widget_get_clipboard(any), text.c_str());
}

void read_clipboard(GtkWidget* any, std::function<void(std::string)> done) {
    gdk_clipboard_read_text_async(
        gtk_widget_get_clipboard(any), nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto fn = take<std::function<void(std::string)>>(data);
            char* text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(src), res, nullptr);
            if (text) {
                (*fn)(text);
                g_free(text);
            }
        },
        new std::function<void(std::string)>(std::move(done)));
}

std::string human_size(std::uint64_t n) {
    char buf[32];
    if (n < 1024) std::snprintf(buf, sizeof buf, "%llu B", static_cast<unsigned long long>(n));
    else if (n < 1024ull * 1024) std::snprintf(buf, sizeof buf, "%.1f KB", n / 1024.0);
    else if (n < 1024ull * 1024 * 1024) std::snprintf(buf, sizeof buf, "%.1f MB", n / 1048576.0);
    else std::snprintf(buf, sizeof buf, "%.2f GB", n / 1073741824.0);
    return buf;
}

GtkWindow* window_of(GtkWidget* w) {
    GtkRoot* root = w ? gtk_widget_get_root(w) : nullptr;
    return root && GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : nullptr;
}

// ------------------------------------------------------------------ Banner

Banner::Banner() {
    revealer_ = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer_), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer_), 150);
    box_ = hbox(10);
    gtk_widget_add_css_class(box_, "banner");
    icon_ = gtk_image_new();
    label_ = label("");
    gtk_label_set_selectable(GTK_LABEL(label_), TRUE);
    gtk_widget_set_hexpand(label_, TRUE);
    GtkWidget* close = gtk_button_new_from_icon_name("window-close-symbolic");
    gtk_widget_add_css_class(close, "flat");
    gtk_widget_set_tooltip_text(close, "Cerrar aviso");
    gtk_widget_set_valign(close, GTK_ALIGN_CENTER);
    on(close, "clicked", [this] { hide(); });
    gtk_box_append(GTK_BOX(box_), icon_);
    gtk_box_append(GTK_BOX(box_), label_);
    gtk_box_append(GTK_BOX(box_), close);
    gtk_revealer_set_child(GTK_REVEALER(revealer_), box_);
}

void Banner::show(const char* kind, const char* icon, const std::string& msg) {
    if (!kind_.empty()) gtk_widget_remove_css_class(box_, kind_.c_str());
    kind_ = kind;
    gtk_widget_add_css_class(box_, kind);
    gtk_image_set_from_icon_name(GTK_IMAGE(icon_), icon);
    gtk_label_set_text(GTK_LABEL(label_), msg.c_str());
    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer_), TRUE);
    // Que un lector de pantalla anuncie el mensaje.
    gtk_accessible_announce(GTK_ACCESSIBLE(label_), msg.c_str(),
                            kind_ == "error" ? GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_HIGH
                                             : GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
}

void Banner::hide() { gtk_revealer_set_reveal_child(GTK_REVEALER(revealer_), FALSE); }

// ------------------------------------------------------------------ Segmented

Segmented::Segmented(const std::vector<std::string>& labels) {
    box_ = hbox(0);
    gtk_widget_add_css_class(box_, "segmented");
    gtk_widget_set_halign(box_, GTK_ALIGN_START);
    for (std::size_t i = 0; i < labels.size(); ++i) {
        GtkWidget* b = gtk_toggle_button_new_with_label(labels[i].c_str());
        if (i > 0) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(b), GTK_TOGGLE_BUTTON(buttons_[0]));
        gtk_box_append(GTK_BOX(box_), b);
        buttons_.push_back(b);
        int index = static_cast<int>(i);
        on(b, "toggled", [this, b, index] {
            if (!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b))) return;
            if (!silent_ && changed_) changed_(index);
        });
    }
    if (!buttons_.empty()) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(buttons_[0]), TRUE);
}

int Segmented::selected() const {
    for (std::size_t i = 0; i < buttons_.size(); ++i)
        if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(buttons_[i]))) return static_cast<int>(i);
    return 0;
}

void Segmented::select(int index) {
    silent_ = true;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(buttons_.at(index)), TRUE);
    silent_ = false;
}

// ------------------------------------------------------------------ DropZone

DropZone::DropZone(const std::string& title, const std::string& hint) {
    button_ = gtk_button_new();
    gtk_widget_add_css_class(button_, "dropzone");
    GtkWidget* inner = vbox(6);
    GtkWidget* icon = gtk_image_new_from_icon_name("document-send-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(icon), 32);
    gtk_widget_add_css_class(icon, "dim");
    gtk_box_append(GTK_BOX(inner), icon);
    gtk_box_append(GTK_BOX(inner), label(title, "strong", 0.5f));
    gtk_box_append(GTK_BOX(inner), label(hint, "dim", 0.5f));
    gtk_button_set_child(GTK_BUTTON(button_), inner);
    gtk_accessible_update_property(GTK_ACCESSIBLE(button_), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   (title + ". " + hint).c_str(), -1);

    on(button_, "clicked", [this] {
        choose_files(button_, "Elegir archivos", [this](std::vector<fs::path> p) {
            if (files_ && !p.empty()) files_(std::move(p));
        });
    });

    GtkDropTarget* target = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
    g_signal_connect(target, "enter",
                     G_CALLBACK(+[](GtkDropTarget*, double, double, gpointer self) -> GdkDragAction {
                         gtk_widget_add_css_class(static_cast<DropZone*>(self)->button_, "active");
                         return GDK_ACTION_COPY;
                     }),
                     this);
    g_signal_connect(target, "leave", G_CALLBACK(+[](GtkDropTarget*, gpointer self) {
                         gtk_widget_remove_css_class(static_cast<DropZone*>(self)->button_, "active");
                     }),
                     this);
    g_signal_connect(target, "drop",
                     G_CALLBACK(+[](GtkDropTarget*, const GValue* value, double, double,
                                    gpointer self) -> gboolean {
                         auto* z = static_cast<DropZone*>(self);
                         gtk_widget_remove_css_class(z->button_, "active");
                         auto* list = static_cast<GdkFileList*>(g_value_get_boxed(value));
                         std::vector<fs::path> paths;
                         GSList* files = gdk_file_list_get_files(list);
                         for (GSList* l = files; l; l = l->next) {
                             if (char* p = g_file_get_path(G_FILE(l->data))) {
                                 paths.push_back(path_from_utf8(p));
                                 g_free(p);
                             }
                         }
                         g_slist_free(files);
                         if (z->files_ && !paths.empty()) z->files_(std::move(paths));
                         return TRUE;
                     }),
                     this);
    gtk_widget_add_controller(button_, GTK_EVENT_CONTROLLER(target));
}

// ------------------------------------------------------------------ KeySelector

KeySelector::KeySelector(AppState& state, bool need_private) : state_(state), need_private_(need_private) {
    dropdown_ = gtk_drop_down_new(G_LIST_MODEL(gtk_string_list_new(nullptr)), nullptr);
    gtk_widget_set_hexpand(dropdown_, TRUE);
    refresh();
    state_.keys_changed.connect([this] { refresh(); });
}

void KeySelector::set_need_private(bool need) {
    if (need == need_private_) return;
    need_private_ = need;
    refresh();
}

void KeySelector::refresh() {
    std::string keep;
    if (const KeyEntry* k = selected()) keep = k->fingerprint;
    shown_.clear();
    for (const auto& k : state_.keys())
        if (!need_private_ || k.has_private()) shown_.push_back(k);
    GtkStringList* model = gtk_string_list_new(nullptr);
    for (const auto& k : shown_) {
        std::string text = k.label;
        if (k.has_private() && !need_private_) text += " (tuya)";
        gtk_string_list_append(model, text.c_str());
    }
    if (shown_.empty())
        gtk_string_list_append(model, need_private_ ? "No tienes claves privadas: crea una en Claves"
                                                    : "No hay claves: crea o importa una en Claves");
    gtk_drop_down_set_model(GTK_DROP_DOWN(dropdown_), G_LIST_MODEL(model));
    g_object_unref(model);
    gtk_widget_set_sensitive(dropdown_, !shown_.empty());
    if (!keep.empty()) select_fingerprint(keep);
}

const KeyEntry* KeySelector::selected() const {
    guint i = gtk_drop_down_get_selected(GTK_DROP_DOWN(dropdown_));
    return i < shown_.size() ? &shown_[i] : nullptr;
}

void KeySelector::select_fingerprint(const std::string& fp) {
    for (std::size_t i = 0; i < shown_.size(); ++i)
        if (shown_[i].fingerprint == fp) gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown_), static_cast<guint>(i));
}

// ------------------------------------------------------------------ diálogos

void choose_files(GtkWidget* parent, const std::string& title,
                  std::function<void(std::vector<fs::path>)> done) {
    GtkFileDialog* d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, title.c_str());
    gtk_file_dialog_open_multiple(
        d, window_of(parent), nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto fn = take<std::function<void(std::vector<fs::path>)>>(data);
            GListModel* files = gtk_file_dialog_open_multiple_finish(GTK_FILE_DIALOG(src), res, nullptr);
            if (!files) return;
            auto paths = paths_of(files);
            g_object_unref(files);
            (*fn)(std::move(paths));
        },
        new std::function<void(std::vector<fs::path>)>(std::move(done)));
    g_object_unref(d);
}

void choose_file(GtkWidget* parent, const std::string& title, std::function<void(fs::path)> done) {
    GtkFileDialog* d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, title.c_str());
    gtk_file_dialog_open(
        d, window_of(parent), nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto fn = take<std::function<void(fs::path)>>(data);
            GFile* f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, nullptr);
            if (!f) return;
            char* p = g_file_get_path(f);
            g_object_unref(f);
            if (!p) return;
            fs::path path = path_from_utf8(p);
            g_free(p);
            (*fn)(path);
        },
        new std::function<void(fs::path)>(std::move(done)));
    g_object_unref(d);
}

void choose_save(GtkWidget* parent, const std::string& title, const std::string& suggested,
                 std::function<void(fs::path)> done) {
    GtkFileDialog* d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, title.c_str());
    gtk_file_dialog_set_initial_name(d, suggested.c_str());
    gtk_file_dialog_save(
        d, window_of(parent), nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto fn = take<std::function<void(fs::path)>>(data);
            GFile* f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, nullptr);
            if (!f) return;
            char* p = g_file_get_path(f);
            g_object_unref(f);
            if (!p) return;
            fs::path path = path_from_utf8(p);
            g_free(p);
            (*fn)(path);
        },
        new std::function<void(fs::path)>(std::move(done)));
    g_object_unref(d);
}

void choose_folder(GtkWidget* parent, const std::string& title, std::function<void(fs::path)> done) {
    GtkFileDialog* d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, title.c_str());
    gtk_file_dialog_select_folder(
        d, window_of(parent), nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto fn = take<std::function<void(fs::path)>>(data);
            GFile* f = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(src), res, nullptr);
            if (!f) return;
            char* p = g_file_get_path(f);
            g_object_unref(f);
            if (!p) return;
            fs::path path = path_from_utf8(p);
            g_free(p);
            (*fn)(path);
        },
        new std::function<void(fs::path)>(std::move(done)));
    g_object_unref(d);
}

void confirm(GtkWidget* parent, const std::string& message, const std::string& detail,
             const std::string& accept, std::function<void()> on_yes) {
    GtkAlertDialog* a = gtk_alert_dialog_new("%s", message.c_str());
    gtk_alert_dialog_set_detail(a, detail.c_str());
    const char* buttons[] = {"Cancelar", accept.c_str(), nullptr};
    gtk_alert_dialog_set_buttons(a, buttons);
    gtk_alert_dialog_set_cancel_button(a, 0);
    gtk_alert_dialog_set_default_button(a, 0);
    gtk_alert_dialog_choose(
        a, window_of(parent), nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto fn = take<std::function<void()>>(data);
            int choice = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(src), res, nullptr);
            if (choice == 1) (*fn)();
        },
        new std::function<void()>(std::move(on_yes)));
    g_object_unref(a);
}

void open_in_system(GtkWidget* parent, const fs::path& path) {
    GFile* f = g_file_new_for_path(path_to_utf8(path).c_str());
    GtkFileLauncher* l = gtk_file_launcher_new(f);
    gtk_file_launcher_launch(l, window_of(parent), nullptr, nullptr, nullptr);
    g_object_unref(l);
    g_object_unref(f);
}

}  // namespace cronk::ui
