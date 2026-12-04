// Motor de rondas de Cronk: cifrado de bloques de 128 bits con S-box, matriz binaria H y subclaves.
#pragma once

#include <memory>
#include <vector>

#include "core/bytes.hpp"
#include "core/sbox.hpp"

namespace cronk {

// Matriz 128×128 sobre GF(2) invertible, con su inversa. Bit k de un bloque = bit (7 − k mod 8)
// del byte k / 8 (el más significativo primero).
class BinaryMatrix {
public:
    using Row = std::array<std::uint64_t, 2>;

    // Genera la H pública de Cronk desde una semilla pública fija.
    static BinaryMatrix cronk();
    // Genera matrices al azar con `seed` hasta encontrar una invertible y bien difusora.
    static BinaryMatrix generate(std::uint64_t seed, unsigned* tries = nullptr);

    Block mul(const Block& x) const { return apply(*forward_, x); }
    Block mul_inverse(const Block& y) const { return apply(*backward_, y); }

    int min_column_weight() const;  // a cuántos bits de salida afecta, como mínimo, un bit de entrada
    const std::vector<Row>& rows() const { return rows_; }

private:
    // Tablas por byte: para cada uno de los 16 bytes de entrada y sus 256 valores, el aporte a la
    // salida. Así H·x son 16 búsquedas y 16 XOR en vez de 128 productos escalares de 128 bits.
    using Tables = std::array<std::array<Block, 256>, 16>;
    static Block apply(const Tables& t, const Block& x);
    static Tables build_tables(const std::vector<Row>& rows);

    std::vector<Row> rows_;
    // Compartidas: copiar la matriz no duplica los 128 KB de tablas, que nunca cambian.
    std::shared_ptr<const Tables> forward_, backward_;

    BinaryMatrix(std::vector<Row> rows, std::vector<Row> inverse_rows);
};

using KeySchedule = std::vector<Block>;  // K0 .. K_rondas

// Una ronda: sustituir (S-box en los 32 nibbles) → mezclar (H·x) → sumar subclave.
class RoundEngine {
public:
    static constexpr int kDefaultRounds = 8;

    RoundEngine(SBox sbox, BinaryMatrix h, int rounds = kDefaultRounds);
    static const RoundEngine& cronk();  // S-box y H de Cronk, 8 rondas

    int rounds() const { return rounds_; }
    const SBox& sbox() const { return sbox_; }
    const BinaryMatrix& h() const { return h_; }

    // K0 = clave; K_r = H·S(K_{r−1}) ⊕ c_r. Las constantes c_r rompen la simetría entre rondas:
    // sin ellas una clave con todos los bytes iguales daría subclaves parecidas entre sí.
    KeySchedule expand_key(const Block& key) const;

    Block encrypt(const Block& plain, const KeySchedule& ks) const;
    Block decrypt(const Block& cipher, const KeySchedule& ks) const;

    // Estados intermedios de un cifrado, para el modo Proceso: entrada, tras K0 y tras cada ronda.
    std::vector<Block> trace_encrypt(const Block& plain, const KeySchedule& ks) const;

    Block substitute(const Block& x) const;
    Block substitute_inverse(const Block& x) const;

private:
    SBox sbox_;
    BinaryMatrix h_;
    int rounds_;
    std::array<std::uint8_t, 256> byte_sbox_{}, byte_sbox_inv_{};  // dos nibbles por byte
    std::vector<Block> constants_;
};

}  // namespace cronk
