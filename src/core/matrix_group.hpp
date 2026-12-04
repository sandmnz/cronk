// Parte asimétrica: el grupo de matrices 2×2 invertibles módulo un primo p.
#pragma once

#include <gmpxx.h>

#include <string>

#include "core/bytes.hpp"

namespace cronk {

// Matriz 2×2 [[a, b], [c, d]] con entradas en Z_p.
struct Mat2 {
    mpz_class a, b, c, d;

    static Mat2 identity() { return {1, 0, 0, 1}; }
    bool operator==(const Mat2& o) const { return a == o.a && b == o.b && c == o.c && d == o.d; }
    bool operator!=(const Mat2& o) const { return !(*this == o); }
    std::string to_string() const;  // "[[a, b], [c, d]]" en decimal (para el ejemplo a mano)
};

// Parámetros públicos del grupo: primo p, orden primo q del subgrupo y generador G.
struct GroupParams {
    std::string profile;  // "p1536", "p1024", "p512", "mano"...
    mpz_class p;
    mpz_class q;
    Mat2 g;

    std::size_t element_bytes() const;  // bytes de una entrada de matriz (los de p)
    unsigned p_bits() const;

    // Comprueba que los parámetros sirven: p y q primos, q | p + 1, G ≠ I y G^q = I.
    // El perfil "mano" (p = 11) solo se usa para el ejemplo de la exposición y no exige q primo.
    bool validate(std::string* why = nullptr) const;
};

class MatrixGroup {
public:
    explicit MatrixGroup(GroupParams params) : params_(std::move(params)) {}

    const GroupParams& params() const { return params_; }
    const mpz_class& p() const { return params_.p; }

    Mat2 mul(const Mat2& x, const Mat2& y) const;
    // Exponenciación rápida (cuadrado y multiplica): unas 2·log2(e) multiplicaciones.
    Mat2 pow(const Mat2& base, const mpz_class& e) const;
    Mat2 g_pow(const mpz_class& e) const { return pow(params_.g, e); }

    // Valida una matriz recibida: entradas en [0, p), A ≠ I, A^q = I y A·G = G·A.
    // Sin esto un atacante podría mandar una matriz de orden pequeño y aprender bits del secreto.
    bool is_valid_element(const Mat2& m) const;

    Bytes encode(const Mat2& m) const;  // 4 entradas, cada una en element_bytes() bytes
    Mat2 decode(const std::uint8_t* data) const;
    std::size_t encoded_size() const { return 4 * params_.element_bytes(); }

private:
    GroupParams params_;
};

// Perfiles incluidos. Los grandes se generaron una vez con `cronk-cli parametros` y se fijan aquí
// (como hacen los grupos estándar de Diffie-Hellman) para no esperar la búsqueda de primos.
GroupParams builtin_profile(const std::string& name);
const char* const* builtin_profile_names();  // terminado en nullptr
std::string default_profile_name();
std::string profile_description(const std::string& name);

// Genera parámetros nuevos: q primo de q_bits, p = 2·k·q − 1 primo de p_bits y G de orden q.
GroupParams generate_params(unsigned p_bits, unsigned q_bits, const std::string& profile_name);

Bytes mpz_to_bytes(const mpz_class& v, std::size_t len);
mpz_class mpz_from_bytes(const std::uint8_t* data, std::size_t len);

}  // namespace cronk
