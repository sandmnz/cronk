#include <bit>

#include "core/matrix_group.hpp"
#include "core/round_engine.hpp"
#include "ui/pages.hpp"

namespace cronk::ui {

namespace {

std::string bits4(unsigned v) {
    std::string s;
    for (int i = 3; i >= 0; --i) s += ((v >> i) & 1) ? '1' : '0';
    return s;
}

// H·x sobre GF(2) con H de 4×4 (filas como bits, el más significativo a la izquierda).
unsigned mul4(const unsigned rows[4], unsigned x) {
    unsigned out = 0;
    for (int i = 0; i < 4; ++i) {
        unsigned dot = std::popcount(rows[i] & x) & 1;
        out |= dot << (3 - i);
    }
    return out;
}

}  // namespace

Trace hand_example_trace() {
    Trace t;
    GroupParams gp = builtin_profile("mano");
    MatrixGroup g(gp);
    Mat2 Y = g.g_pow(2), A = g.g_pow(3), S1 = g.pow(Y, 3), S2 = g.pow(A, 2);

    t.push_back({"Parámetros públicos",
                 "Todos conocen el primo p y la matriz G. Aquí p = 11 para poder hacerlo a mano; Cronk usa "
                 "primos de 512 a 1536 bits.",
                 {{"p", gp.p.get_str()}, {"G", gp.g.to_string()}, {"Orden de G", "120 (G^120 = I)"}}});
    t.push_back({"Clave de Bob",
                 "Bob elige un secreto x y publica Y = G^x. Recuperar x a partir de Y es el problema "
                 "difícil (logaritmo discreto).",
                 {{"Privada x", "2"}, {"Pública Y = G^2", Y.to_string()}}});
    t.push_back({"Ana cifra: matriz efímera",
                 "Para cada mensaje Ana elige un número a nuevo al azar y envía A = G^a junto al cifrado.",
                 {{"Efímero a", "3"}, {"A = G^3", A.to_string()}}});
    t.push_back({"Secreto compartido",
                 "Ana calcula Y^a y Bob calcula A^x. Los dos obtienen G^(a*x) sin haberlo enviado nunca.",
                 {{"Ana: Y^3", S1.to_string()},
                  {"Bob: A^2", S2.to_string()},
                  {"¿Coinciden?", S1 == S2 ? "sí" : "no"}}});

    // Una ronda en miniatura con 4 bits y la S-box de Cronk.
    const SBox& sb = RoundEngine::cronk().sbox();
    const unsigned H[4] = {0b1101, 0b0110, 0b0011, 0b1001};
    unsigned m = 0b1011, iv = 0b0110, k0 = 0b0110, k1 = 0b1010;
    unsigned x0 = m ^ iv;
    unsigned x1 = x0 ^ k0;
    unsigned s = sb.apply(static_cast<std::uint8_t>(x1));
    unsigned h = mul4(H, s);
    unsigned c = h ^ k1;
    t.push_back({"Ronda en miniatura (4 bits)",
                 "Con el secreto se derivan las subclaves y cada bloque pasa por las rondas: S-box "
                 "(confusión), matriz H (difusión) y suma de subclave. Aquí una ronda con 4 bits; Cronk "
                 "usa bloques de 128 bits, H de 128x128 y 8 rondas.",
                 {{"Mensaje", bits4(m)},
                  {"XOR IV (CBC)", bits4(iv) + " a " + bits4(x0)},
                  {"XOR K0", bits4(k0) + " a " + bits4(x1)},
                  {"S-box", bits4(x1) + " a " + bits4(s) + "   (S = " + sb.to_string() + ")"},
                  {"H por x", "H = [1101, 0110, 0011, 1001] a " + bits4(h)},
                  {"XOR K1", bits4(k1) + " a " + bits4(c)},
                  {"Bloque cifrado", bits4(c)}}});
    return t;
}

ProcessPage::ProcessPage(AppState& state, Navigate) : state_(state) {
    GtkWidget* page = vbox(14);
    gtk_box_append(GTK_BOX(page), page_header("Proceso", "El último cifrado, paso a paso."));
    gtk_box_append(GTK_BOX(page), mode_.widget());
    caption_ = label("", "dim");
    gtk_box_append(GTK_BOX(page), caption_);
    steps_ = vbox(12);
    gtk_box_append(GTK_BOX(page), steps_);
    root_ = page_scroller(page);

    mode_.on_changed([this](int) { refresh(); });
    state_.trace_changed.connect([this] {
        mode_.select(0);
        refresh();
    });
    refresh();
}

void ProcessPage::refresh() {
    if (mode_.selected() == 1) {
        gtk_label_set_text(GTK_LABEL(caption_), "Ejemplo con números pequeños, el mismo de la exposición.");
        show_trace(hand_example_trace());
        return;
    }
    if (state_.trace().empty()) {
        gtk_label_set_text(GTK_LABEL(caption_),
                           "Aún no hay nada. Cifra un texto o mira el ejemplo a mano.");
        show_trace({});
        return;
    }
    gtk_label_set_text(GTK_LABEL(caption_), state_.trace_title().c_str());
    show_trace(state_.trace());
}

void ProcessPage::show_trace(const Trace& trace) {
    while (GtkWidget* child = gtk_widget_get_first_child(steps_)) gtk_box_remove(GTK_BOX(steps_), child);
    int n = 1;
    for (const TraceStep& step : trace) {
        GtkWidget* c = card(10);
        GtkWidget* head = hbox(10);
        GtkWidget* num = label(std::to_string(n++), "step-number", 0.5f);
        gtk_widget_set_valign(num, GTK_ALIGN_START);
        GtkWidget* titles = vbox(2);
        gtk_widget_set_hexpand(titles, TRUE);
        gtk_box_append(GTK_BOX(titles), label(step.title, "strong"));
        if (!step.description.empty()) gtk_box_append(GTK_BOX(titles), label(step.description, "dim"));
        gtk_box_append(GTK_BOX(head), num);
        gtk_box_append(GTK_BOX(head), titles);
        gtk_box_append(GTK_BOX(c), head);
        for (const auto& [name, value] : step.values) {
            GtkWidget* v = vbox(3);
            gtk_box_append(GTK_BOX(v), label(name, "value-name"));
            GtkWidget* val = label(value, "mono");
            gtk_widget_add_css_class(val, "value");
            gtk_label_set_selectable(GTK_LABEL(val), TRUE);
            gtk_box_append(GTK_BOX(v), val);
            gtk_widget_set_margin_start(v, 34);
            gtk_box_append(GTK_BOX(c), v);
        }
        gtk_box_append(GTK_BOX(steps_), c);
    }
}

}  // namespace cronk::ui
