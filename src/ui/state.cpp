#include "ui/state.hpp"

#include <glib.h>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>

namespace cronk::ui {

namespace {

constexpr std::size_t kMaxHistory = 500;

std::string read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

void write_file(const fs::path& p, const std::string& text, bool secret) {
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) throw CryptoError("No se pudo escribir " + path_to_utf8(p));
        out << text;
    }
#ifndef _WIN32
    if (secret) fs::permissions(tmp, fs::perms::owner_read | fs::perms::owner_write);
#else
    (void)secret;
#endif
    fs::rename(tmp, p);
}

// Nombre de archivo seguro a partir del nombre que puso el usuario.
std::string safe_name(const std::string& label) {
    std::string out;
    for (unsigned char c : label) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c >= 0x80) out += static_cast<char>(c);
        else if (c == ' ') out += '_';
    }
    while (!out.empty() && out.front() == '.') out.erase(out.begin());
    if (out.empty()) out = "clave";
    if (out.size() > 60) out.resize(60);
    return out;
}

std::string clean_field(std::string s) {
    for (char& c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}

std::vector<std::string> split_tabs(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : line) {
        if (c == '\t') {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    out.push_back(cur);
    return out;
}

}  // namespace

fs::path path_from_utf8(const std::string& s) {
#ifdef _WIN32
    return fs::path(std::u8string(s.begin(), s.end()));
#else
    return fs::path(s);
#endif
}

std::string path_to_utf8(const fs::path& p) {
#ifdef _WIN32
    auto u8 = p.u8string();
    return std::string(u8.begin(), u8.end());
#else
    return p.string();
#endif
}

AppState::AppState() {
    fs::path config = path_from_utf8(g_get_user_config_dir()) / "cronk";
    fs::path data = path_from_utf8(g_get_user_data_dir()) / "cronk";
    std::error_code ec;
    fs::create_directories(config, ec);
    fs::create_directories(data / "claves", ec);
    config_file_ = config / "ajustes.ini";
    history_file_ = data / "historial.tsv";
    keys_dir_ = data / "claves";
    settings_.profile = default_profile_name();
    load_settings();
    load_history();
    reload_keys();
}

// ------------------------------------------------------------------ ajustes

void AppState::load_settings() {
    GKeyFile* kf = g_key_file_new();
    std::string path = path_to_utf8(config_file_);
    if (g_key_file_load_from_file(kf, path.c_str(), G_KEY_FILE_NONE, nullptr)) {
        auto get = [&](const char* key, std::string& out) {
            if (gchar* v = g_key_file_get_string(kf, "cronk", key, nullptr)) {
                out = v;
                g_free(v);
            }
        };
        get("tema", settings_.theme);
        get("perfil", settings_.profile);
        get("carpeta_salida", settings_.output_dir);
        GError* err = nullptr;
        gboolean h = g_key_file_get_boolean(kf, "cronk", "historial", &err);
        if (!err) settings_.history = h;
        g_clear_error(&err);
    }
    g_key_file_free(kf);
    // Un valor desconocido (archivo editado a mano o de otra versión) vuelve al de fábrica.
    if (settings_.theme != "claro" && settings_.theme != "oscuro") settings_.theme = "sistema";
    bool known = false;
    for (auto n = builtin_profile_names(); *n; ++n) known |= settings_.profile == *n;
    if (!known) settings_.profile = default_profile_name();
}

void AppState::save_settings() {
    GKeyFile* kf = g_key_file_new();
    g_key_file_set_string(kf, "cronk", "tema", settings_.theme.c_str());
    g_key_file_set_string(kf, "cronk", "perfil", settings_.profile.c_str());
    g_key_file_set_string(kf, "cronk", "carpeta_salida", settings_.output_dir.c_str());
    g_key_file_set_boolean(kf, "cronk", "historial", settings_.history);
    gsize len = 0;
    gchar* data = g_key_file_to_data(kf, &len, nullptr);
    try {
        write_file(config_file_, std::string(data, len), false);
    } catch (...) {
    }
    g_free(data);
    g_key_file_free(kf);
    settings_changed.emit();
}

// ------------------------------------------------------------------ claves

void AppState::reload_keys() {
    std::map<std::string, KeyEntry> by_fp;
    std::error_code ec;
    for (const auto& item : fs::directory_iterator(keys_dir_, ec)) {
        if (!item.is_regular_file()) continue;
        auto ext = item.path().extension();
        if (ext != ".pub" && ext != ".priv") continue;
        try {
            std::string text = read_file(item.path());
            PublicKey pub = ext == ".priv" ? PrivateKey::parse(text).pub : PublicKey::parse(text);
            KeyEntry& e = by_fp[pub.fingerprint_text()];
            e.label = pub.label;
            e.profile = pub.params.profile;
            e.fingerprint = pub.fingerprint_text();
            (ext == ".priv" ? e.priv_path : e.pub_path) = item.path();
        } catch (const std::exception&) {
            // Un archivo dañado no impide usar los demás.
        }
    }
    keys_.clear();
    for (auto& [fp, e] : by_fp) keys_.push_back(std::move(e));
    // Primero las propias (con privada), luego por nombre.
    std::sort(keys_.begin(), keys_.end(), [](const KeyEntry& a, const KeyEntry& b) {
        if (a.has_private() != b.has_private()) return a.has_private();
        return a.label < b.label;
    });
    keys_changed.emit();
}

fs::path AppState::free_key_path(const std::string& label, const char* ext) const {
    std::string base = safe_name(label);
    fs::path p = keys_dir_ / (base + ext);
    for (int i = 2; fs::exists(p); ++i) p = keys_dir_ / (base + "-" + std::to_string(i) + ext);
    return p;
}

KeyEntry AppState::generate_key(const std::string& label, const std::string& profile) {
    std::string name = label.empty() ? "yo" : label;
    PrivateKey key = generate_keypair(builtin_profile(profile), name);
    fs::path priv = free_key_path(name, ".priv");
    fs::path pub = priv;
    pub.replace_extension(".pub");
    write_file(priv, key.serialize(), true);
    write_file(pub, key.pub.serialize(), false);
    reload_keys();
    return *find_key(key.pub.fingerprint_text());
}

KeyEntry AppState::import_key(const std::string& text) {
    KeyKind kind = detect_key_kind(text);
    if (kind == KeyKind::Unknown)
        throw CryptoError("Eso no parece una clave de Cronk (falta la línea BEGIN CRONK ... KEY).");
    if (kind == KeyKind::Private) {
        PrivateKey key = PrivateKey::parse(text);
        const KeyEntry* existing = find_key(key.pub.fingerprint_text());
        if (existing && existing->has_private()) throw CryptoError("Esa clave privada ya está en tu lista.");
        fs::path priv = free_key_path(key.pub.label, ".priv");
        write_file(priv, key.serialize(), true);
        if (!existing) {
            fs::path pub = priv;
            pub.replace_extension(".pub");
            if (!fs::exists(pub)) write_file(pub, key.pub.serialize(), false);
        }
        reload_keys();
        return *find_key(key.pub.fingerprint_text());
    }
    PublicKey pub = PublicKey::parse(text);
    if (find_key(pub.fingerprint_text())) throw CryptoError("Esa clave pública ya está en tu lista.");
    write_file(free_key_path(pub.label, ".pub"), pub.serialize(), false);
    reload_keys();
    return *find_key(pub.fingerprint_text());
}

void AppState::remove_key(const KeyEntry& entry) {
    std::error_code ec;
    if (!entry.pub_path.empty()) fs::remove(entry.pub_path, ec);
    if (!entry.priv_path.empty()) fs::remove(entry.priv_path, ec);
    reload_keys();
}

PublicKey AppState::load_public(const KeyEntry& entry) const {
    if (!entry.pub_path.empty()) return PublicKey::parse(read_file(entry.pub_path));
    return load_private(entry).pub;
}

PrivateKey AppState::load_private(const KeyEntry& entry) const {
    if (entry.priv_path.empty()) throw CryptoError("No tienes la clave privada de \"" + entry.label + "\".");
    return PrivateKey::parse(read_file(entry.priv_path));
}

const KeyEntry* AppState::find_key(const std::string& fingerprint) const {
    for (const auto& k : keys_)
        if (k.fingerprint == fingerprint) return &k;
    return nullptr;
}

// ------------------------------------------------------------------ historial

std::string AppState::now_text() {
    GDateTime* now = g_date_time_new_now_local();
    gchar* s = g_date_time_format(now, "%Y-%m-%d %H:%M");
    std::string out = s;
    g_free(s);
    g_date_time_unref(now);
    return out;
}

void AppState::load_history() {
    std::ifstream in(history_file_, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        auto f = split_tabs(line);
        if (f.size() < 9) continue;
        HistoryEntry e{f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7] == "ok", f[8]};
        history_.push_back(std::move(e));
    }
}

void AppState::save_history() const {
    std::ostringstream out;
    for (const auto& e : history_) {
        out << clean_field(e.when) << '\t' << clean_field(e.operation) << '\t' << clean_field(e.kind)
            << '\t' << clean_field(e.item) << '\t' << clean_field(e.key) << '\t' << clean_field(e.size)
            << '\t' << clean_field(e.duration) << '\t' << (e.ok ? "ok" : "error") << '\t'
            << clean_field(e.result) << '\n';
    }
    try {
        write_file(history_file_, out.str(), false);
    } catch (...) {
    }
}

void AppState::add_history(HistoryEntry entry) {
    if (!settings_.history) return;
    history_.push_back(std::move(entry));
    if (history_.size() > kMaxHistory) history_.erase(history_.begin(), history_.end() - kMaxHistory);
    save_history();
    history_changed.emit();
}

void AppState::clear_history() {
    history_.clear();
    std::error_code ec;
    fs::remove(history_file_, ec);
    history_changed.emit();
}

// ------------------------------------------------------------------ proceso

void AppState::set_trace(std::string title, Trace trace) {
    trace_title_ = std::move(title);
    trace_ = std::move(trace);
    trace_changed.emit();
}

}  // namespace cronk::ui
