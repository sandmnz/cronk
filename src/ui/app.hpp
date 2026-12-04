// Raíz de composición: crea el estado, el tema, las páginas y la ventana.
#pragma once

#include <gtk/gtk.h>

#include <memory>
#include <vector>

#include "ui/pages.hpp"
#include "ui/state.hpp"
#include "ui/theme.hpp"

namespace cronk::ui {

class App {
public:
    App();
    ~App();
    int run(int argc, char** argv);

private:
    GtkApplication* app_;
    GtkWidget* window_ = nullptr;
    GtkWidget *stack_ = nullptr, *sidebar_ = nullptr;
    std::unique_ptr<AppState> state_;
    Theme theme_;
    std::vector<std::unique_ptr<Page>> pages_;
    FilesPage* files_ = nullptr;

    void activate();
    void open(GFile** files, int n);
    void build_window();
    void go(const std::string& id);
};

}  // namespace cronk::ui
