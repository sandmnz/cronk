#include "core/matrix_group.hpp"

#include <sstream>

#include "core/random.hpp"

namespace cronk {

std::string Mat2::to_string() const {
    std::ostringstream s;
    s << "[[" << a.get_str() << ", " << b.get_str() << "], [" << c.get_str() << ", "
      << d.get_str() << "]]";
    return s.str();
}

std::size_t GroupParams::element_bytes() const {
    return (mpz_sizeinbase(p.get_mpz_t(), 2) + 7) / 8;
}

unsigned GroupParams::p_bits() const {
    return static_cast<unsigned>(mpz_sizeinbase(p.get_mpz_t(), 2));
}

bool GroupParams::validate(std::string* why) const {
    auto fail = [&](const char* msg) {
        if (why) *why = msg;
        return false;
    };
    // 40 rondas de Miller-Rabin: la probabilidad de aceptar un compuesto es menor que 4^-40.
    if (mpz_probab_prime_p(p.get_mpz_t(), 40) == 0) return fail("p no es primo.");
    bool hand_example = profile == "mano";
    if (!hand_example) {
        if (mpz_probab_prime_p(q.get_mpz_t(), 40) == 0) return fail("q no es primo.");
        mpz_class p1 = p + 1;
        if (mpz_divisible_p(p1.get_mpz_t(), q.get_mpz_t()) == 0)
            return fail("q no divide a p + 1: el subgrupo caería dentro de Z_p.");
    }
    MatrixGroup grp(*this);
    for (const mpz_class* e : {&g.a, &g.b, &g.c, &g.d})
        if (*e < 0 || *e >= p) return fail("G tiene entradas fuera de [0, p).");
    if (g == Mat2::identity()) return fail("G es la identidad.");
    if (grp.pow(g, q) != Mat2::identity()) return fail("G^q no es la identidad.");
    return true;
}

Mat2 MatrixGroup::mul(const Mat2& x, const Mat2& y) const {
    const mpz_class& m = params_.p;
    Mat2 r{(x.a * y.a + x.b * y.c) % m, (x.a * y.b + x.b * y.d) % m,
           (x.c * y.a + x.d * y.c) % m, (x.c * y.b + x.d * y.d) % m};
    return r;
}

Mat2 MatrixGroup::pow(const Mat2& base, const mpz_class& e) const {
    Mat2 result = Mat2::identity();
    Mat2 b = base;
    std::size_t bits = mpz_sizeinbase(e.get_mpz_t(), 2);
    for (std::size_t i = bits; i-- > 0;) {
        result = mul(result, result);
        if (mpz_tstbit(e.get_mpz_t(), i)) result = mul(result, b);
    }
    return result;
}

bool MatrixGroup::is_valid_element(const Mat2& m) const {
    for (const mpz_class* e : {&m.a, &m.b, &m.c, &m.d})
        if (*e < 0 || *e >= params_.p) return false;
    if (m == Mat2::identity()) return false;
    if (pow(m, params_.q) != Mat2::identity()) return false;
    // Las potencias de G conmutan con G; una matriz que no conmuta no salió de G^a.
    return mul(m, params_.g) == mul(params_.g, m);
}

Bytes mpz_to_bytes(const mpz_class& v, std::size_t len) {
    Bytes out(len, 0);
    std::size_t count = 0;
    std::size_t needed = (mpz_sizeinbase(v.get_mpz_t(), 2) + 7) / 8;
    if (v == 0) return out;
    if (needed > len) throw CryptoError("Número demasiado grande para su campo.");
    mpz_export(out.data() + (len - needed), &count, 1, 1, 1, 0, v.get_mpz_t());
    return out;
}

mpz_class mpz_from_bytes(const std::uint8_t* data, std::size_t len) {
    mpz_class v;
    mpz_import(v.get_mpz_t(), len, 1, 1, 1, 0, data);
    return v;
}

Bytes MatrixGroup::encode(const Mat2& m) const {
    std::size_t n = params_.element_bytes();
    Bytes out;
    out.reserve(4 * n);
    for (const mpz_class* e : {&m.a, &m.b, &m.c, &m.d}) {
        Bytes part = mpz_to_bytes(*e, n);
        out.insert(out.end(), part.begin(), part.end());
    }
    return out;
}

Mat2 MatrixGroup::decode(const std::uint8_t* data) const {
    std::size_t n = params_.element_bytes();
    return {mpz_from_bytes(data, n), mpz_from_bytes(data + n, n), mpz_from_bytes(data + 2 * n, n),
            mpz_from_bytes(data + 3 * n, n)};
}

// --------------------------------------------------------------------------------- generación

static mpz_class legendre_symbol(const mpz_class& a, const mpz_class& p) {
    return mpz_legendre(a.get_mpz_t(), p.get_mpz_t());
}

GroupParams generate_params(unsigned p_bits, unsigned q_bits, const std::string& profile_name) {
    if (q_bits + 8 > p_bits) throw std::invalid_argument("q debe ser bastante menor que p");
    GroupParams gp;
    gp.profile = profile_name;
    mpz_class low_q = mpz_class(1) << (q_bits - 1), high_q = (mpz_class(1) << q_bits) - 1;
    mpz_nextprime(gp.q.get_mpz_t(), random_range(low_q, high_q).get_mpz_t());

    // p = 2·k·q − 1 garantiza q | p + 1: el subgrupo de orden q vive en F_{p²} y no en Z_p,
    // así que el logaritmo discreto hay que resolverlo en el cuerpo de p² elementos.
    mpz_class low_p = mpz_class(1) << (p_bits - 1), high_p = (mpz_class(1) << p_bits) - 1;
    mpz_class two_q = 2 * gp.q;
    for (;;) {
        mpz_class k = random_range((low_p + 1) / two_q + 1, (high_p + 1) / two_q);
        gp.p = two_q * k - 1;
        if (mpz_probab_prime_p(gp.p.get_mpz_t(), 40)) break;
    }

    // Matriz compañera de x² − c1·x − c0 con discriminante no cuadrado: el polinomio es
    // irreducible y sus potencias se comportan como elementos de F_{p²}.
    MatrixGroup grp(gp);
    mpz_class cofactor = (gp.p * gp.p - 1) / gp.q;
    for (;;) {
        mpz_class c0 = random_range(1, gp.p - 1), c1 = random_range(0, gp.p - 1);
        mpz_class disc = (c1 * c1 + 4 * c0) % gp.p;
        if (legendre_symbol(disc, gp.p) != -1) continue;
        Mat2 companion{0, 1, c0, c1};
        gp.g = grp.pow(companion, cofactor);
        if (gp.g != Mat2::identity()) break;
    }
    return gp;
}

}  // namespace cronk
