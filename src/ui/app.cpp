#include "ui/app.hpp"

namespace cronk::ui {

App::App() {
    app_ = gtk_application_new("io.github.gremmstart.Cronk", G_APPLICATION_HANDLES_OPEN);
    g_signal_connect_swapped(app_, "activate", G_CALLBACK(+[](App* self) { self->activate(); }), this);
    g_signal_connect(app_, "open",
                     G_CALLBACK(+[](GApplication*, GFile** files, int n, const char*, App* self) {
                         self->open(files, n);
                     }),
                     this);
    g_signal_connect_swapped(app_, "shutdown", G_CALLBACK(+[](App* self) {
                                 for (auto& p : self->pages_) p->shutdown();
                             }),
                             this);
}

App::~App() {
    pages_.clear();
    g_object_unref(app_);
}

int App::run(int argc, char** argv) { return g_application_run(G_APPLICATION(app_), argc, argv); }

void App::activate() {
    if (!window_) build_window();
    gtk_window_present(GTK_WINDOW(window_));
}

void App::open(GFile** files, int n) {
    activate();
    std::vector<fs::path> paths;
    for (int i = 0; i < n; ++i) {
        if (char* p = g_file_get_path(files[i])) {
            paths.push_back(path_from_utf8(p));
            g_free(p);
        }
    }
    go("archivos");
    files_->add_files(std::move(paths));
}

void App::go(const std::string& id) {
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        if (id == pages_[i]->id()) {
            GtkListBoxRow* row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(sidebar_), static_cast<int>(i));
            gtk_list_box_select_row(GTK_LIST_BOX(sidebar_), row);
        }
    }
}

void App::build_window() {
    state_ = std::make_unique<AppState>();
    theme_.install();
    theme_.set_mode(state_->settings().theme);

    Navigate nav = [this](const std::string& id) { go(id); };
    pages_.push_back(std::make_unique<TextPage>(*state_, nav));
    auto files = std::make_unique<FilesPage>(*state_, nav);
    files_ = files.get();
    pages_.push_back(std::move(files));
    pages_.push_back(std::make_unique<KeysPage>(*state_, nav));
    pages_.push_back(std::make_unique<ProcessPage>(*state_, nav));
    pages_.push_back(std::make_unique<HistoryPage>(*state_, nav));
    pages_.push_back(std::make_unique<SettingsPage>(*state_, theme_, nav));

    window_ = gtk_application_window_new(app_);
    gtk_window_set_title(GTK_WINDOW(window_), "Cronk");
    gtk_window_set_icon_name(GTK_WINDOW(window_), "cronk");
    gtk_window_set_default_size(GTK_WINDOW(window_), 1060, 760);
    gtk_widget_add_css_class(window_, "cronk");

    GtkWidget* root = hbox(0);

    // Barra lateral
    GtkWidget* side = vbox(0);
    gtk_widget_add_css_class(side, "sidebar");
    gtk_widget_set_size_request(side, 210, -1);
    gtk_box_append(GTK_BOX(side), label("Cronk", "brand"));
    gtk_box_append(GTK_BOX(side), label("Cifrado con matrices", "brand-sub"));
    sidebar_ = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(sidebar_), GTK_SELECTION_BROWSE);
    gtk_accessible_update_property(GTK_ACCESSIBLE(sidebar_), GTK_ACCESSIBLE_PROPERTY_LABEL, "Secciones", -1);
    gtk_box_append(GTK_BOX(side), sidebar_);
    GtkWidget* fill = vbox(0);
    gtk_widget_set_vexpand(fill, TRUE);
    gtk_box_append(GTK_BOX(side), fill);
    GtkWidget* version = label(std::string("Versión ") + CRONK_VERSION, "dim");
    gtk_widget_add_css_class(version, "small");
    gtk_widget_set_margin_start(version, 8);
    gtk_box_append(GTK_BOX(side), version);

    // Contenido
    stack_ = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(stack_), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(stack_), 120);
    gtk_widget_add_css_class(stack_, "content");
    gtk_widget_set_hexpand(stack_, TRUE);

    for (const auto& p : pages_) {
        GtkWidget* row = hbox(10);
        gtk_box_append(GTK_BOX(row), gtk_image_new_from_icon_name(p->icon()));
        gtk_box_append(GTK_BOX(row), gtk_label_new(p->title()));
        gtk_list_box_append(GTK_LIST_BOX(sidebar_), row);
        gtk_stack_add_named(GTK_STACK(stack_), p->widget(), p->id());
    }
    g_signal_connect(sidebar_, "row-selected",
                     G_CALLBACK(+[](GtkListBox*, GtkListBoxRow* row, App* self) {
                         if (!row) return;
                         int i = gtk_list_box_row_get_index(row);
                         gtk_stack_set_visible_child_name(GTK_STACK(self->stack_), self->pages_.at(i)->id());
                     }),
                     this);
    gtk_list_box_select_row(GTK_LIST_BOX(sidebar_), gtk_list_box_get_row_at_index(GTK_LIST_BOX(sidebar_), 0));
    // CRONK_PAGE=claves abre directamente esa página (útil para capturas y pruebas).
    if (const char* start = g_getenv("CRONK_PAGE")) go(start);

    gtk_box_append(GTK_BOX(root), side);
    gtk_box_append(GTK_BOX(root), stack_);
    gtk_window_set_child(GTK_WINDOW(window_), root);

    // Ctrl+1..6 cambia de página; Ctrl+Q cierra.
    GtkEventController* keys = gtk_shortcut_controller_new();
    gtk_shortcut_controller_set_scope(GTK_SHORTCUT_CONTROLLER(keys), GTK_SHORTCUT_SCOPE_GLOBAL);
    for (std::size_t i = 0; i < pages_.size() && i < 9; ++i) {
        std::string accel = "<Control>" + std::to_string(i + 1);
        GtkShortcutAction* action = gtk_callback_action_new(
            +[](GtkWidget*, GVariant*, gpointer data) -> gboolean {
                auto* pair = static_cast<std::pair<App*, std::string>*>(data);
                pair->first->go(pair->second);
                return TRUE;
            },
            new std::pair<App*, std::string>(this, pages_[i]->id()),
            [](gpointer d) { delete static_cast<std::pair<App*, std::string>*>(d); });
        gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(keys),
                                             gtk_shortcut_new(gtk_shortcut_trigger_parse_string(accel.c_str()), action));
    }
    gtk_shortcut_controller_add_shortcut(
        GTK_SHORTCUT_CONTROLLER(keys),
        gtk_shortcut_new(gtk_shortcut_trigger_parse_string("<Control>q"), gtk_named_action_new("window.close")));
    gtk_widget_add_controller(window_, keys);

    // Si el sistema cambia de claro a oscuro mientras la app está abierta.
    g_signal_connect_swapped(window_, "notify::is-active", G_CALLBACK(+[](App* self) {
                                 if (self->state_->settings().theme == "sistema") self->theme_.apply();
                             }),
                             this);
}

}  // namespace cronk::ui
