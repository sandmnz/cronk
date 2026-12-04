// S-box de 4 bits: la única pieza no lineal del motor de rondas.
#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace cronk {

class SBox {
public:
    using Table = std::array<std::uint8_t, 16>;

    explicit SBox(const Table& table);  // lanza std::invalid_argument si no es biyectiva

    // La S-box de Cronk. Salió de `cronk-cli sbox buscar` con la semilla pública "Cronk".
    static SBox cronk();

    std::uint8_t apply(std::uint8_t x) const { return table_[x & 0xF]; }
    std::uint8_t invert(std::uint8_t y) const { return inverse_[y & 0xF]; }
    const Table& table() const { return table_; }
    std::string to_string() const;  // "9 5 0 6 ..." en hexadecimal

    // Métricas de calidad. Para 4 bits lo óptimo es uniformidad 4 y linealidad 8.
    int differential_uniformity() const;  // máx. #{x : S(x⊕a) ⊕ S(x) = b}, a ≠ 0
    int linearity() const;                // máx. |Σ (−1)^(a·x ⊕ b·S(x))|, b ≠ 0
    int min_degree() const;               // menor grado algebraico de los 4 bits de salida
    int fixed_points() const;             // x con S(x) = x
    int opposite_fixed_points() const;    // x con S(x) = x ⊕ 0xF
    bool is_optimal() const;              // todo lo anterior en su mejor valor

    // Busca una S-box óptima recorriendo permutaciones de un generador público con `seed`.
    static SBox search(std::uint64_t seed, unsigned long* tries = nullptr);

private:
    Table table_{};
    Table inverse_{};
};

}  // namespace cronk
