// cronk-cli: la misma criptografía que la app, desde la terminal.
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "core/cryptor.hpp"
#include "core/keys.hpp"
#include "core/matrix_group.hpp"
#include "core/round_engine.hpp"
#include "core/sbox.hpp"

namespace fs = std::filesystem;
using namespace cronk;

namespace {

std::string read_all(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw CryptoError("No se puede abrir " + path.string());
    return {std::istreambuf_iterator<char>(in), {}};
}

void write_all(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw CryptoError("No se puede escribir " + path.string());
    out << text;
}

std::string read_stdin() { return {std::istreambuf_iterator<char>(std::cin), {}}; }

void usage() {
    std::cout <<
        "Cronk " CRONK_VERSION " — cifrado asimétrico con matrices 2×2 y motor de rondas propio\n\n"
        "Uso:\n"
        "  cronk-cli generar <nombre> [--perfil p1536|p1024|p512] [--salida DIR]\n"
        "  cronk-cli cifrar <clave.pub> <archivo> [destino.crnk]\n"
        "  cronk-cli descifrar <clave.priv> <archivo.crnk> [carpeta]\n"
        "  cronk-cli cifrar-texto <clave.pub> [texto]        (sin texto: lee la entrada estándar)\n"
        "  cronk-cli descifrar-texto <clave.priv> [CRONK1:...]\n"
        "  cronk-cli huella <clave>\n"
        "  cronk-cli sbox evaluar \"5 3 C 4 7 0 A F B 8 9 2 E 1 D 6\"\n"
        "  cronk-cli sbox buscar [semilla]\n"
        "  cronk-cli parametros <bits de p> [bits de q] [nombre]\n"
        "  cronk-cli perfiles\n"
        "  cronk-cli demo                                     (el ejemplo a mano con p = 11)\n";
}

const char* flag(const std::vector<std::string>& args, const std::string& name) {
    for (std::size_t i = 0; i + 1 < args.size(); ++i)
        if (args[i] == name) return args[i + 1].c_str();
    return nullptr;
}

std::string strip(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

void print_sbox_report(const SBox& s) {
    std::cout << "S-box:                    " << s.to_string() << "\n"
              << "Uniformidad diferencial:  " << s.differential_uniformity() << " (óptimo 4)\n"
              << "Linealidad:               " << s.linearity() << " (óptimo 8)\n"
              << "Grado algebraico mínimo:  " << s.min_degree() << " (óptimo 3)\n"
              << "Puntos fijos:             " << s.fixed_points() << " (ideal 0)\n"
              << "Puntos fijos opuestos:    " << s.opposite_fixed_points() << " (ideal 0)\n"
              << "Veredicto:                " << (s.is_optimal() ? "óptima" : "no óptima") << "\n";
}

int cmd_generar(const std::vector<std::string>& a) {
    if (a.size() < 2) return usage(), 2;
    std::string profile = flag(a, "--perfil") ? flag(a, "--perfil") : default_profile_name();
    fs::path dir = flag(a, "--salida") ? flag(a, "--salida") : ".";
    auto key = generate_keypair(builtin_profile(profile), a[1]);
    fs::create_directories(dir);
    fs::path pub = dir / (a[1] + ".pub"), priv = dir / (a[1] + ".priv");
    write_all(pub, key.pub.serialize());
    write_all(priv, key.serialize());
#ifndef _WIN32
    fs::permissions(priv, fs::perms::owner_read | fs::perms::owner_write);
#endif
    std::cout << "Clave pública:  " << pub.string() << "  (compártela)\n"
              << "Clave privada:  " << priv.string() << "  (guárdala, no la compartas)\n"
              << "Perfil:         " << profile << "\n"
              << "Huella:         " << key.pub.fingerprint_text() << "\n";
    return 0;
}

int cmd_cifrar(const std::vector<std::string>& a) {
    if (a.size() < 3) return usage(), 2;
    auto pub = PublicKey::parse(read_all(a[1]));
    fs::path src = a[2];
    fs::path dst = a.size() > 3 ? fs::path(a[3]) : unique_path(fs::path(src.string() + kFileExtension));
    Cryptor().encrypt_file(pub, src, dst);
    std::cout << "Cifrado: " << dst.string() << "\n";
    return 0;
}

int cmd_descifrar(const std::vector<std::string>& a) {
    if (a.size() < 3) return usage(), 2;
    auto key = PrivateKey::parse(read_all(a[1]));
    fs::path src = a[2];
    fs::path dir = a.size() > 3 ? fs::path(a[3]) : src.parent_path();
    if (dir.empty()) dir = ".";
    auto out = Cryptor().decrypt_file(key, src, dir);
    std::cout << "Descifrado: " << out.string() << "\n";
    return 0;
}

int cmd_cifrar_texto(const std::vector<std::string>& a) {
    if (a.size() < 2) return usage(), 2;
    auto pub = PublicKey::parse(read_all(a[1]));
    std::string text = a.size() > 2 ? a[2] : read_stdin();
    std::cout << Cryptor().encrypt_text(pub, text) << "\n";
    return 0;
}

int cmd_descifrar_texto(const std::vector<std::string>& a) {
    if (a.size() < 2) return usage(), 2;
    auto key = PrivateKey::parse(read_all(a[1]));
    std::string text = a.size() > 2 ? a[2] : read_stdin();
    std::cout << Cryptor().decrypt_text(key, strip(text)) << "\n";
    return 0;
}

int cmd_huella(const std::vector<std::string>& a) {
    if (a.size() < 2) return usage(), 2;
    std::string text = read_all(a[1]);
    PublicKey pub = detect_key_kind(text) == KeyKind::Private ? PrivateKey::parse(text).pub
                                                              : PublicKey::parse(text);
    std::cout << pub.label << "  " << pub.params.profile << "  " << pub.fingerprint_text() << "\n";
    return 0;
}

int cmd_sbox(const std::vector<std::string>& a) {
    if (a.size() >= 3 && a[1] == "evaluar") {
        std::istringstream in(a[2]);
        SBox::Table t{};
        std::string tok;
        std::size_t n = 0;
        while (in >> tok) {
            if (n == 16) throw std::invalid_argument("La S-box debe tener 16 valores.");
            t[n++] = static_cast<std::uint8_t>(std::stoul(tok, nullptr, 16));
        }
        if (n != 16) throw std::invalid_argument("La S-box debe tener 16 valores.");
        print_sbox_report(SBox(t));
        return 0;
    }
    if (a.size() >= 2 && a[1] == "buscar") {
        std::uint64_t seed = a.size() > 2 ? std::stoull(a[2], nullptr, 0) : 0x43726F6E6BULL;  // "Cronk"
        unsigned long tries = 0;
        SBox s = SBox::search(seed, &tries);
        std::cout << "Intentos: " << tries << "\n";
        print_sbox_report(s);
        return 0;
    }
    if (a.size() == 1) {
        print_sbox_report(SBox::cronk());
        return 0;
    }
    return usage(), 2;
}

int cmd_parametros(const std::vector<std::string>& a) {
    if (a.size() < 2) return usage(), 2;
    unsigned p_bits = static_cast<unsigned>(std::stoul(a[1]));
    unsigned q_bits = a.size() > 2 ? static_cast<unsigned>(std::stoul(a[2])) : 256;
    std::string name = a.size() > 3 ? a[3] : "p" + a[1];
    std::cerr << "Buscando primos (puede tardar)...\n";
    auto gp = generate_params(p_bits, q_bits, name);
    std::string why;
    std::cout << "perfil: " << gp.profile << "\n"
              << "p: " << gp.p.get_str(16) << "\n"
              << "q: " << gp.q.get_str(16) << "\n"
              << "g: " << gp.g.a.get_str(16) << "," << gp.g.b.get_str(16) << ","
              << gp.g.c.get_str(16) << "," << gp.g.d.get_str(16) << "\n"
              << "válidos: " << (gp.validate(&why) ? "sí" : "no: " + why) << "\n";
    return 0;
}

int cmd_perfiles() {
    for (auto names = builtin_profile_names(); *names; ++names) {
        std::string n = *names;
        std::cout << (n == default_profile_name() ? "* " : "  ") << n << "  "
                  << profile_description(n) << "\n";
    }
    return 0;
}

int cmd_demo() {
    GroupParams gp = builtin_profile("mano");
    MatrixGroup g(gp);
    mpz_class x = 2, a = 3;
    Mat2 Y = g.g_pow(x), A = g.g_pow(a);
    Mat2 S1 = g.pow(Y, a), S2 = g.pow(A, x);
    std::cout << "Ejemplo a mano con p = " << gp.p.get_str() << "\n"
              << "G           = " << gp.g.to_string() << "\n"
              << "Privada x   = 2,  Pública Y = G^2 = " << Y.to_string() << "\n"
              << "Efímero a   = 3,  A = G^3 = " << A.to_string() << "\n"
              << "Emisor:     S = Y^a = " << S1.to_string() << "\n"
              << "Receptor:   S = A^x = " << S2.to_string() << "\n"
              << (S1 == S2 ? "Coinciden: ambos tienen el mismo secreto.\n" : "¡No coinciden!\n");
    return S1 == S2 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty() || args[0] == "-h" || args[0] == "--help" || args[0] == "ayuda") {
        usage();
        return args.empty() ? 2 : 0;
    }
    try {
        const std::string& c = args[0];
        if (c == "--version" || c == "version") return std::cout << CRONK_VERSION << "\n", 0;
        if (c == "generar") return cmd_generar(args);
        if (c == "cifrar") return cmd_cifrar(args);
        if (c == "descifrar") return cmd_descifrar(args);
        if (c == "cifrar-texto") return cmd_cifrar_texto(args);
        if (c == "descifrar-texto") return cmd_descifrar_texto(args);
        if (c == "huella") return cmd_huella(args);
        if (c == "sbox") return cmd_sbox(args);
        if (c == "parametros") return cmd_parametros(args);
        if (c == "perfiles") return cmd_perfiles();
        if (c == "demo") return cmd_demo();
        std::cerr << "Orden desconocida: " << c << "\n\n";
        usage();
        return 2;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
