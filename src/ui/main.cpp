// Punto de entrada de la interfaz gráfica.
#include "ui/app.hpp"

int main(int argc, char** argv) {
    cronk::ui::App app;
    return app.run(argc, argv);
}
