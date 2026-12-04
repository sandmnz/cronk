// API de alto nivel: cifrar y descifrar bytes, texto y archivos con el formato contenedor de Cronk.
//
// Contenedor:
//   "CRNK" (4) ‖ versión (1) ‖ rondas (1) ‖ bytes por entrada de matriz (2) ‖ huella (8)
//   ‖ A = G^a (4 entradas) ‖ IV (16) ‖ cifrado CBC (múltiplo de 16) ‖ etiqueta CBC-MAC (16)
// El cifrado lleva dentro: largo del nombre (2) ‖ nombre del archivo ‖ datos.
#pragma once

#include <filesystem>
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

#include "core/keys.hpp"
#include "core/modes.hpp"

namespace cronk {

using ProgressFn = std::function<void(std::uint64_t done, std::uint64_t total)>;
using CancelFn = std::function<bool()>;

class CancelledError : public std::runtime_error {
public:
    CancelledError() : std::runtime_error("Operación cancelada.") {}
};

// Un paso del recorrido que muestra la página Proceso.
struct TraceStep {
    std::string title;
    std::string description;
    std::vector<std::pair<std::string, std::string>> values;  // etiqueta → valor monoespaciado
};
using Trace = std::vector<TraceStep>;

inline constexpr const char* kTextPrefix = "CRONK1:";
inline constexpr const char* kFileExtension = ".crnk";

struct DecryptedBytes {
    std::string name;
    Bytes data;
};

class Cryptor {
public:
    explicit Cryptor(const RoundEngine& engine = RoundEngine::cronk()) : engine_(engine) {}

    void encrypt_stream(const PublicKey& to, std::istream& in, std::uint64_t in_size,
                        std::ostream& out, const std::string& name, const ProgressFn& progress = {},
                        const CancelFn& cancel = {}, Trace* trace = nullptr) const;
    // `in` debe permitir volver atrás (archivo o memoria): primero se verifica la etiqueta
    // completa y solo después se descifra, para no entregar nunca datos manipulados.
    std::string decrypt_stream(const PrivateKey& key, std::istream& in, std::ostream& out,
                               const ProgressFn& progress = {}, const CancelFn& cancel = {},
                               Trace* trace = nullptr) const;

    Bytes encrypt_bytes(const PublicKey& to, const Bytes& data, const std::string& name = "",
                        Trace* trace = nullptr) const;
    DecryptedBytes decrypt_bytes(const PrivateKey& key, const Bytes& container,
                                 Trace* trace = nullptr) const;

    std::string encrypt_text(const PublicKey& to, const std::string& utf8,
                             Trace* trace = nullptr) const;  // "CRONK1:..." en Base64
    std::string decrypt_text(const PrivateKey& key, const std::string& armored,
                             Trace* trace = nullptr) const;
    static bool looks_encrypted(const std::string& text);

    // Escribe en un archivo temporal y lo renombra al final: si algo falla o se cancela, no queda
    // un archivo a medias con el nombre definitivo.
    void encrypt_file(const PublicKey& to, const std::filesystem::path& src,
                      const std::filesystem::path& dst, const ProgressFn& progress = {},
                      const CancelFn& cancel = {}) const;
    // Descifra en `dst_dir` con el nombre original guardado dentro (sin pisar archivos existentes).
    std::filesystem::path decrypt_file(const PrivateKey& key, const std::filesystem::path& src,
                                       const std::filesystem::path& dst_dir,
                                       const ProgressFn& progress = {},
                                       const CancelFn& cancel = {}) const;

    const RoundEngine& engine() const { return engine_; }

private:
    const RoundEngine& engine_;
};

std::filesystem::path unique_path(const std::filesystem::path& wanted);

}  // namespace cronk
