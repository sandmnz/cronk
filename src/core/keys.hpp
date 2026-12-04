// Pares de claves de Cronk y su formato de archivo de texto.
#pragma once

#include <string>

#include "core/matrix_group.hpp"

namespace cronk {

struct PublicKey {
    GroupParams params;
    Mat2 y;              // Y = G^x
    std::string label;   // nombre legible ("bob"), no afecta a la criptografía

    // Bytes canónicos que identifican la clave: tamaño de p, p, q, G e Y.
    Bytes canonical_bytes() const;
    // Huella de 8 bytes (resumen propio de canonical_bytes) para reconocer la clave a simple vista.
    Bytes fingerprint() const;
    std::string fingerprint_text() const;  // "a1b2-c3d4-e5f6-0718"

    std::string serialize() const;
    static PublicKey parse(const std::string& text);
};

struct PrivateKey {
    PublicKey pub;
    mpz_class x;  // secreto, en [1, q − 1]

    std::string serialize() const;
    static PrivateKey parse(const std::string& text);
};

PrivateKey generate_keypair(const GroupParams& params, const std::string& label);

// Lee un archivo de clave y dice si es pública o privada (por su cabecera).
enum class KeyKind { Public, Private, Unknown };
KeyKind detect_key_kind(const std::string& text);

}  // namespace cronk
