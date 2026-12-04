// Estado compartido de la app: ajustes, almacén de claves, historial y última traza.
// No depende de GTK más que para las rutas de usuario (GLib), así las páginas solo hablan con esto.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "core/cryptor.hpp"
#include "core/keys.hpp"

namespace cronk::ui {

namespace fs = std::filesystem;

// Aviso simple: las páginas se suscriben y el estado avisa cuando algo cambia.
class Signal {
public:
    void connect(std::function<void()> fn) { slots_.push_back(std::move(fn)); }
    void emit() const {
        for (const auto& s : slots_) s();
    }

private:
    std::vector<std::function<void()>> slots_;
};

struct Settings {
    std::string theme = "sistema";  // sistema | claro | oscuro
    std::string profile;            // perfil para claves nuevas
    bool history = true;
    std::string output_dir;         // vacío: la misma carpeta que el original
};

struct KeyEntry {
    std::string label;
    std::string profile;
    std::string fingerprint;  // texto "xxxx-xxxx-xxxx-xxxx"
    fs::path pub_path;
    fs::path priv_path;       // vacío si solo tenemos la pública (la clave de otra persona)
    bool has_private() const { return !priv_path.empty(); }
};

struct HistoryEntry {
    std::string when;       // "2026-11-29 16:30"
    std::string operation;  // Cifrar | Descifrar
    std::string kind;       // Texto | Archivo
    std::string item;       // nombre del archivo o "Texto (N bytes)"
    std::string key;        // nombre de la clave usada
    std::string size;
    std::string duration;
    bool ok = true;
    std::string result;     // "Listo" o el mensaje de error
};

class AppState {
public:
    AppState();

    // ---- ajustes
    Settings& settings() { return settings_; }
    void save_settings();
    Signal settings_changed;

    // ---- claves (archivos .pub y .priv en la carpeta de datos del usuario)
    const fs::path& keys_dir() const { return keys_dir_; }
    const std::vector<KeyEntry>& keys() const { return keys_; }
    void reload_keys();
    KeyEntry generate_key(const std::string& label, const std::string& profile);
    KeyEntry import_key(const std::string& text);  // lanza CryptoError con un mensaje para el usuario
    void remove_key(const KeyEntry& entry);
    PublicKey load_public(const KeyEntry& entry) const;
    PrivateKey load_private(const KeyEntry& entry) const;
    const KeyEntry* find_key(const std::string& fingerprint) const;
    Signal keys_changed;

    // ---- historial (solo metadatos: nunca texto ni contenido de archivos)
    const std::vector<HistoryEntry>& history() const { return history_; }
    void add_history(HistoryEntry entry);
    void clear_history();
    Signal history_changed;

    // ---- última operación, para la página Proceso
    void set_trace(std::string title, Trace trace);
    const Trace& trace() const { return trace_; }
    const std::string& trace_title() const { return trace_title_; }
    Signal trace_changed;

    static std::string now_text();

private:
    fs::path config_file_, history_file_, keys_dir_;
    Settings settings_;
    std::vector<KeyEntry> keys_;
    std::vector<HistoryEntry> history_;
    Trace trace_;
    std::string trace_title_;

    void load_settings();
    void load_history();
    void save_history() const;
    fs::path free_key_path(const std::string& label, const char* ext) const;
};

// Rutas ↔ UTF-8 (GTK habla UTF-8; en Windows std::filesystem usa UTF-16).
fs::path path_from_utf8(const std::string& s);
std::string path_to_utf8(const fs::path& p);

}  // namespace cronk::ui
