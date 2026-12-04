// Páginas de la barra lateral. Cada una es una clase con su widget raíz; App las coloca en un
// GtkStack. Agregar o quitar una página es tocar solo App::build_pages.
#pragma once

#include <gtk/gtk.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "core/cryptor.hpp"
#include "ui/state.hpp"
#include "ui/theme.hpp"
#include "ui/widgets.hpp"

namespace cronk::ui {

using Navigate = std::function<void(const std::string& page_id)>;

class Page {
public:
    virtual ~Page() = default;
    virtual const char* id() const = 0;
    virtual const char* title() const = 0;
    virtual const char* icon() const = 0;
    GtkWidget* widget() const { return root_; }
    // Se llama al cerrar la app: cancelar trabajos y esperar a los hilos.
    virtual void shutdown() {}

protected:
    GtkWidget* root_ = nullptr;
};

class TextPage : public Page {
public:
    TextPage(AppState& state, Navigate go);
    const char* id() const override { return "texto"; }
    const char* title() const override { return "Texto"; }
    const char* icon() const override { return "document-edit-symbolic"; }

private:
    AppState& state_;
    Navigate go_;
    Segmented mode_{{"Cifrar", "Descifrar"}};
    Banner banner_;
    std::unique_ptr<KeySelector> keys_;
    GtkWidget *key_caption_, *input_caption_, *run_, *to_process_;
    GtkTextView *input_, *output_;
    bool decrypting() const { return mode_.selected() == 1; }
    void update_mode();
    void run();
};

struct FileJob {
    fs::path path;
    std::uint64_t size = 0;
    GtkWidget *row = nullptr, *status = nullptr, *bar = nullptr, *open = nullptr;
    enum class State { Waiting, Running, Done, Failed, Cancelled } state = State::Waiting;
    fs::path result;
};

class FilesPage : public Page {
public:
    FilesPage(AppState& state, Navigate go);
    ~FilesPage() override;
    const char* id() const override { return "archivos"; }
    const char* title() const override { return "Archivos"; }
    const char* icon() const override { return "folder-symbolic"; }
    void shutdown() override;
    // Agrega archivos a la cola (también los que llegan al abrir la app con archivos).
    void add_files(std::vector<fs::path> paths);

private:
    AppState& state_;
    Navigate go_;
    Segmented mode_{{"Cifrar", "Descifrar"}};
    Banner banner_;
    DropZone drop_{"Arrastra archivos aquí", "o pulsa para elegirlos. Cualquier tipo y tamaño."};
    std::unique_ptr<KeySelector> keys_;
    GtkWidget *key_caption_, *list_, *list_card_, *dest_label_, *run_, *cancel_, *clear_;
    std::vector<std::unique_ptr<FileJob>> jobs_;
    std::thread worker_;
    std::atomic<bool> cancel_flag_{false};
    bool running_ = false;
    bool decrypting() const { return mode_.selected() == 1; }
    void update_mode();
    void update_buttons();
    void update_destination();
    void start();
    void finish();
};

class KeysPage : public Page {
public:
    KeysPage(AppState& state, Navigate go);
    const char* id() const override { return "claves"; }
    const char* title() const override { return "Claves"; }
    const char* icon() const override { return "dialog-password-symbolic"; }

private:
    AppState& state_;
    Navigate go_;
    Banner banner_;
    GtkWidget *name_, *profile_, *list_, *empty_;
    void refresh();
    void generate();
    void import_text(const std::string& text);
};

class ProcessPage : public Page {
public:
    ProcessPage(AppState& state, Navigate go);
    const char* id() const override { return "proceso"; }
    const char* title() const override { return "Proceso"; }
    const char* icon() const override { return "view-list-bullet-symbolic"; }

private:
    AppState& state_;
    Segmented mode_{{"Última operación", "Ejemplo a mano"}};
    GtkWidget *steps_, *caption_;
    void refresh();
    void show_trace(const Trace& trace);
};

// Ejemplo para la exposición: Diffie-Hellman con matrices 2×2 módulo 11 y una ronda en miniatura.
Trace hand_example_trace();

class HistoryPage : public Page {
public:
    HistoryPage(AppState& state, Navigate go);
    const char* id() const override { return "historial"; }
    const char* title() const override { return "Historial"; }
    const char* icon() const override { return "document-open-recent-symbolic"; }

private:
    AppState& state_;
    GtkWidget *list_, *empty_, *list_card_, *clear_;
    void refresh();
};

class SettingsPage : public Page {
public:
    SettingsPage(AppState& state, Theme& theme, Navigate go);
    const char* id() const override { return "ajustes"; }
    const char* title() const override { return "Ajustes"; }
    const char* icon() const override { return "emblem-system-symbolic"; }

private:
    AppState& state_;
    Theme& theme_;
};

}  // namespace cronk::ui
