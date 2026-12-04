// Tema visual: los mismos tokens que PyCronk (estilo macOS, colores sólidos), en CSS de GTK.
#pragma once

#include <gtk/gtk.h>

#include <string>

namespace cronk::ui {

class Theme {
public:
    // Instala el proveedor CSS en la pantalla y empieza a seguir el tema del sistema.
    void install();
    // "sistema" | "claro" | "oscuro".
    void set_mode(const std::string& mode);
    bool dark() const { return dark_; }

    static bool system_prefers_dark();
    // Vuelve a mirar el tema del sistema (al recuperar el foco o cuando GSettings avisa).
    void apply();

private:
    GtkCssProvider* provider_ = nullptr;
    std::string mode_ = "sistema";
    bool dark_ = false;
    bool applied_once_ = false;
};

}  // namespace cronk::ui
