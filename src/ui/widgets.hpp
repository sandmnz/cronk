// Piezas de interfaz reutilizables, en C++ sobre la API C de GTK 4.
#pragma once

#include <gtk/gtk.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "ui/state.hpp"

namespace cronk::ui {

// Conecta una función a una señal. Se conecta "swapped", así funciona con cualquier señal sin
// valor de retorno sin importar cuántos argumentos traiga (clicked, changed, notify::...).
void on(gpointer instance, const char* signal, std::function<void()> fn);
// Ejecuta `fn` en el hilo de la interfaz (se puede llamar desde un hilo de trabajo).
void run_on_main(std::function<void()> fn);

GtkWidget* label(const std::string& text, const char* css_class = nullptr, float xalign = 0.0f);
// Etiqueta corta de una sola línea (títulos dentro de filas, donde partirla quedaría mal).
GtkWidget* caption(const std::string& text, const char* css_class = "strong");
GtkWidget* page_header(const std::string& title, const std::string& subtitle);
GtkWidget* section_title(const std::string& text);
GtkWidget* card(int spacing = 12);
GtkWidget* hbox(int spacing = 8);
GtkWidget* vbox(int spacing = 8);
GtkWidget* button(const std::string& text, const char* icon = nullptr, bool primary = false);
GtkWidget* spacer();  // ocupa el espacio sobrante en una fila
GtkWidget* page_scroller(GtkWidget* page);
GtkWidget* text_field(GtkTextView** view_out, bool monospace, bool editable, int min_height);
std::string text_of(GtkTextView* view);
void set_text(GtkTextView* view, const std::string& text);
void copy_to_clipboard(GtkWidget* any, const std::string& text);
void read_clipboard(GtkWidget* any, std::function<void(std::string)> done);
std::string human_size(std::uint64_t bytes);
GtkWindow* window_of(GtkWidget* w);

// Mensaje en línea (error, éxito, información) en lugar de ventanas emergentes.
class Banner {
public:
    Banner();
    GtkWidget* widget() const { return revealer_; }
    void error(const std::string& msg) { show("error", "dialog-error-symbolic", msg); }
    void success(const std::string& msg) { show("success", "emblem-ok-symbolic", msg); }
    void info(const std::string& msg) { show("info", "dialog-information-symbolic", msg); }
    void hide();

private:
    GtkWidget *revealer_, *box_, *icon_, *label_;
    std::string kind_;
    void show(const char* kind, const char* icon, const std::string& msg);
};

// Control segmentado al estilo macOS: botones conmutables agrupados.
class Segmented {
public:
    explicit Segmented(const std::vector<std::string>& labels);
    GtkWidget* widget() const { return box_; }
    int selected() const;
    void select(int index);  // no avisa a on_changed
    void on_changed(std::function<void(int)> fn) { changed_ = std::move(fn); }

private:
    GtkWidget* box_;
    std::vector<GtkWidget*> buttons_;
    std::function<void(int)> changed_;
    bool silent_ = false;
};

// Zona para soltar archivos; también se puede pulsar para abrir el selector.
class DropZone {
public:
    DropZone(const std::string& title, const std::string& hint);
    GtkWidget* widget() const { return button_; }
    void on_files(std::function<void(std::vector<fs::path>)> fn) { files_ = std::move(fn); }

private:
    GtkWidget* button_;
    std::function<void(std::vector<fs::path>)> files_;
};

// Selector de clave: lista las claves del almacén (todas o solo las que tienen privada).
class KeySelector {
public:
    KeySelector(AppState& state, bool need_private);
    GtkWidget* widget() const { return dropdown_; }
    void set_need_private(bool need);
    const KeyEntry* selected() const;
    void select_fingerprint(const std::string& fp);

private:
    AppState& state_;
    bool need_private_;
    GtkWidget* dropdown_;
    std::vector<KeyEntry> shown_;
    void refresh();
};

// Diálogos del sistema (asíncronos; si el usuario cancela no se llama a la función).
void choose_files(GtkWidget* parent, const std::string& title,
                  std::function<void(std::vector<fs::path>)> done);
void choose_file(GtkWidget* parent, const std::string& title, std::function<void(fs::path)> done);
void choose_save(GtkWidget* parent, const std::string& title, const std::string& suggested,
                 std::function<void(fs::path)> done);
void choose_folder(GtkWidget* parent, const std::string& title, std::function<void(fs::path)> done);
void confirm(GtkWidget* parent, const std::string& message, const std::string& detail,
             const std::string& accept, std::function<void()> on_yes);
void open_in_system(GtkWidget* parent, const fs::path& path);

}  // namespace cronk::ui
