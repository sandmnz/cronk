#include "core/matrix_group.hpp"
#include "core/sbox.hpp"

#include <stdexcept>

namespace cronk {

namespace {

struct ProfileHex {
    const char* name;
    const char* description;
    const char* p;
    const char* q;
    const char* g[4];
};

// Generados con `cronk-cli parametros` (q primo de 256 bits, p = 2·k·q − 1 primo, G de orden q).
// Con 2×2 la seguridad es la del logaritmo discreto en un cuerpo de p² elementos.
constexpr ProfileHex kProfiles[] = {
    {"p1536",
     "p de 1536 bits: cuerpo de 3072 bits (recomendado)",
     "f7665755d518a895ad50c55cc360760cfa63eb375b52cb5f989fc4b78a73e3b609ad214265c67b1e4133da30ce4301846af36bbe657b5277e834fb9909663eaec0be8931308ae8e49fad4dc780b63e2addfd821370ddbc2ba73685349a2f4b1b2492c3564fcc98c6885babfe851b32e94928a0763336199fb158b6e5f0fd60649e410586f0d315c2d3ff9e62876d5db1753a636e90ad36fc812f01f69d73dac5eeb52e0b14c1cd4a07b5f76500e13eb19df2dbb62ed92c3b499632cf5cffdf4f",
     "834eee3dace9ca9c961c8a4b17f85b830b1d659ed78b5b2de71f61d9e5c6b17d",
     {"1adb39b642ffecde3fb7987102230153b8c82277c33ef77fa84713d56fb3eb2d7c07b21f16170d788fcff179d0ddf15249949139bb90e383e73a8c336d52f9bfc47dbea6e25ee8fc3cee2aa3448f00da53b53bcb8436b7d21712b5c347a2af8731f11d09e71d9447d57729393aade61cac9077c80eedc734f1fe90ce77cd3967a8917b48b85174a3a0635785ef1e6a48716b9ec262f3785fb954b13ef5b0d7237416c2bd3b30fcba8b235599dec329dd5056c045289b13566ffdebe67d117c4d",
      "e2403411bf2d2dc0dac4266b39908303ce7fdaabba98035c51c4c10b89d8186f91f210e063961ebf0507bcae8ac9ecda00b5d706c71c8b6e89c4e4ba822ffccc47038085fa8cfd12552a5a38487bc22c1f953a40fd19838293658160704d2d10a0343a9fbcf2af8aca38cdcb3c85cb564f4bc7e05c92d899a262f278d8c6ba54a18d6123bd4870e8ee195dab74b7613090be2f48b4f8c0b0192bcf9a3ffd9c7f5e39c4dcb6d7b6ad2e7300ea7c02daa2bdbd97a5d08003b2267c5d469350a467",
      "22f9a7bd7f348b6758ef374c48e1ea75b5ddacee98eb0725f83bc7c0f322152ff783eee2cae5f6a23b39dab1174606a69ba6690a87f263dad5219c1e6e73e59fdf00cb2f469e64d053149ad280958c661ebaf4eebfe4d853e6757fe5a40c866d98ef4eaf1b2f1949e7f81a24b512b0ccdfd65dfbf4391be82755dd4a8c89aff776d9fa21992a3ee21993bf455bc4a599def2f932f683d55e0efcfc673e02f44f002da388982e3d2cd54da9e6d120ccdcd4a013230f0553bdc75a7ae9b96b967b",
      "9cbc2ce930df544217c66368f6c0496d6a04fb8a40437e893b34cfd9d39f3652b11412cd2daa3b3ea5f23d05c9e7e0b323edb5d75cf7834e94e9fe5a0f38d985ad4693fcd1dbcaf12d10cedc4a3af955635067ab62b36f439104f14ed625e664b8b43766f0d301650a417a2d7f2bd156107dc78b7f1e6656eff65b846630e3fd98a7689ca7107748ae157483335dff38028b3ddc8fbafe5cd27809768eebeb9f8a836cb54a81df038e1bfac26d03fea056405ea789cba4aecc05f300613a5a2a"}},
    {"p1024",
     "p de 1024 bits: cuerpo de 2048 bits (mínimo aceptable)",
     "ef593d4a393a8f08326ee2a481e6a8bf459795812491ff5f27b2d08b55cdd987fae2668de8f8368251523860e4b87be3fe0cc715e1c5a6ccfd1f9d6a7a5b4e8d7ed33cba4aee1bfe16a830ff753d7e7f137565724e5987f9d079f63d62fc75057613e221dfc4466d35b423db90ff07a8e185c1a94631064ce26be473a7d3405d",
     "c520eba37489f85190bf00f63e32cf6e95a191481540b0b1e7515dd0efefc2cb",
     {"6438a72fc91954fb4a8a89e39e452590531c06fa0c895c588a0a14cfbd6aeaaa50e28f10f89f8078ae8aec95f33e5ae6ce4eace9ce9c5e4243a00d589a4f6e1d342e291973870007dd2ea95347750c5528f438d726f77d66b8d056a25a8cdbb575f7ac6a7ebe9f68944f0dc80780436e4fed9605e4241090d486a2f310b302a4",
      "6c07ba8d46b95137de127576a3f615a1091d559b983ab89bedb98ee398925016bc4202d6f5f4dbfc41bc3142bafe2a805abc8934731bc111ea150b8ea91fe80fc06ba76eb265ad974840badddb453ab40e13d48262417e051158e9e79278136b2e5035a5ed4ba42af6e8012a00236e7d917afa0815c3ae5aa3b0760caf6ee5fa",
      "8571fbde18f25de74b7f3e856bfc05e6e0a20a461e7e879004d02f8b22c0d171a70895287b494ec2fb8eb2380a938e3f64a627a1ef5bba7d4eb40c7c74609b71f8a7986d63fab83a93639fed8db7b00d94cc569c9c50adfae57eceb339ce68eea6045fffa4618babc24a23c8a007a3d5a53512e3bbd1f7f92a3e80c3b216c4ba",
      "6912cb877828dceb323e2a65a7335f9b706ad116be5aab3cd05ce95062bb804d3cc122ba73e046e245de779a992eebb5f177eb37e04b89ef7cdd0d84da52835d70d25d0cbdc02b42a70e5f637134144f2b56dbe48c17916cccb49e18a7656b6657f14b3d32977f7d01ba451294cee29568562120d79dbf9e4e8f6c7c75aff149"}},
    {"p512",
     "p de 512 bits: cuerpo de 1024 bits (rápido, inseguro)",
     "fe5791258de8a8c49029e30c865a99345201b4fde338e045bb50d64fdd51b9aea36a26a7aa5d379c5b8ab7ad9f8c0fd4466a1fc9b092c035b58d4c0c8659eb71",
     "869cd6c339e5f2a64f64e4d0c6c5681b8c08dcc4872cb83c13b98b9b2f904cf3",
     {"a0490015031d1a77c00892686eecac4ab442cd20acdbcfc5a7ec0628bbf827d60494eb99dcf05ad640182b28a6ed77ee1ef8ac24e32021117adac87cd6212e28",
      "d1eed22178c769ee3d3888b60a348e5a0d1a74208c86095276c8d574b619aaa0aba56c3e0814bfdf34f7e120e92d9bc54565ab0e1035ff1861adda855fbf23b9",
      "c28ab839c24e00e48e11fb3c1cdf386b7211fe4a924e4d1ef8a397aaa1de37ffe8bf870828ebdb211e896f06b1ee440af4ade612aeba12787d4d52546efdd11d",
      "50de265468d6f3174a28053c1fd55509a22d40ee827da81f2ee4a1f4bd49c48bbe0ae2ab0d87b7cefce8c5c7aefb129ec4a4cd4daa6ff287f763f70d902d26e4"}},
    {"pruebas",
     "p de 64 bits: solo para pruebas automáticas",
     "df4a480ee8924a6f",
     "a4ed7fad",
     {"5eec73ef8a93bc1d",
      "8c830af8c52e65ea",
      "dedfed73e3bbf342",
      "261f3282577f654d"}},
};

mpz_class hex_mpz(const char* s) { return mpz_class(s, 16); }

}  // namespace

const char* const* builtin_profile_names() {
    static const char* const names[] = {"p1536", "p1024", "p512", nullptr};
    return names;
}

std::string default_profile_name() { return "p1536"; }

std::string profile_description(const std::string& name) {
    for (const auto& p : kProfiles)
        if (name == p.name) return p.description;
    if (name == "mano") return "p = 11: el ejemplo a mano de la exposición";
    return name;
}

GroupParams builtin_profile(const std::string& name) {
    if (name == "mano") {
        // El ejemplo de la exposición: G = [[0,1],[3,1]] tiene orden 120 módulo 11.
        return {"mano", 11, 120, {0, 1, 3, 1}};
    }
    for (const auto& p : kProfiles)
        if (name == p.name)
            return {p.name, hex_mpz(p.p), hex_mpz(p.q),
                    {hex_mpz(p.g[0]), hex_mpz(p.g[1]), hex_mpz(p.g[2]), hex_mpz(p.g[3])}};
    throw std::invalid_argument("Perfil desconocido: " + name);
}

// La S-box de Cronk: la primera permutación óptima que da la búsqueda con la semilla pública
// 0x43726F6E6B ("Cronk" en ASCII), intento 486. Se puede comprobar con `cronk-cli sbox buscar`.
SBox SBox::cronk() {
    return SBox({0x5, 0x3, 0xC, 0x4, 0x7, 0x0, 0xA, 0xF, 0xB, 0x8, 0x9, 0x2, 0xE, 0x1, 0xD, 0x6});
}

}  // namespace cronk
