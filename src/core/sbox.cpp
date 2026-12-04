#include "core/sbox.hpp"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <sstream>
#include <stdexcept>

#include "core/random.hpp"

namespace cronk {

SBox::SBox(const Table& table) : table_(table) {
    std::array<bool, 16> seen{};
    for (int x = 0; x < 16; ++x) {
        if (table[x] > 15 || seen[table[x]]) throw std::invalid_argument("La S-box no es biyectiva.");
        seen[table[x]] = true;
        inverse_[table[x]] = static_cast<std::uint8_t>(x);
    }
}

std::string SBox::to_string() const {
    std::ostringstream s;
    for (int x = 0; x < 16; ++x) s << (x ? " " : "") << std::uppercase << std::hex << int(table_[x]);
    return s.str();
}

int SBox::differential_uniformity() const {
    int worst = 0;
    for (int a = 1; a < 16; ++a) {
        int count[16] = {};
        for (int x = 0; x < 16; ++x) ++count[table_[x] ^ table_[x ^ a]];
        worst = std::max(worst, *std::max_element(count, count + 16));
    }
    return worst;
}

int SBox::linearity() const {
    int worst = 0;
    for (int b = 1; b < 16; ++b)
        for (int a = 0; a < 16; ++a) {
            int sum = 0;
            for (int x = 0; x < 16; ++x)
                sum += (std::popcount(static_cast<unsigned>((a & x) ^ (b & table_[x]))) & 1) ? -1 : 1;
            worst = std::max(worst, std::abs(sum));
        }
    return worst;
}

int SBox::min_degree() const {
    int lowest = 4;
    for (int bit = 0; bit < 4; ++bit) {
        // Transformada de Möbius: de la tabla de verdad a la forma normal algebraica (ANF).
        int anf[16];
        for (int x = 0; x < 16; ++x) anf[x] = (table_[x] >> bit) & 1;
        for (int step = 1; step < 16; step <<= 1)
            for (int x = 0; x < 16; ++x)
                if (x & step) anf[x] ^= anf[x ^ step];
        int degree = 0;
        for (int m = 0; m < 16; ++m)
            if (anf[m]) degree = std::max(degree, std::popcount(static_cast<unsigned>(m)));
        lowest = std::min(lowest, degree);
    }
    return lowest;
}

int SBox::fixed_points() const {
    int n = 0;
    for (int x = 0; x < 16; ++x) n += table_[x] == x;
    return n;
}

int SBox::opposite_fixed_points() const {
    int n = 0;
    for (int x = 0; x < 16; ++x) n += table_[x] == (x ^ 0xF);
    return n;
}

bool SBox::is_optimal() const {
    // Grado 3 es el máximo posible en una permutación de 4 bits; con grado 2 alguna salida sería
    // cuadrática y abriría ataques algebraicos más baratos.
    return differential_uniformity() == 4 && linearity() == 8 && min_degree() == 3 &&
           fixed_points() == 0 && opposite_fixed_points() == 0;
}

SBox SBox::search(std::uint64_t seed, unsigned long* tries) {
    SplitMix64 rng(seed);
    unsigned long n = 0;
    for (;;) {
        ++n;
        Table t;
        for (int i = 0; i < 16; ++i) t[i] = static_cast<std::uint8_t>(i);
        for (int i = 15; i > 0; --i) std::swap(t[i], t[rng.next() % (i + 1)]);  // Fisher-Yates
        SBox candidate(t);
        if (candidate.is_optimal()) {
            if (tries) *tries = n;
            return candidate;
        }
    }
}

}  // namespace cronk
