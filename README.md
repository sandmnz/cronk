# Cronk

Cronk cifra **textos y archivos** con un esquema asimétrico propio:

- **Parte asimétrica:** Diffie-Hellman con **matrices 2×2 módulo un primo p**.
- **Parte que cifra los bits:** un **motor de rondas propio** con S-box de 4 bits, una matriz binaria H de 128×128 y **8 rondas**.

La aplicación está escrita en **C++20 con GTK 4** y tiene la misma estructura que PyCronk: barra lateral con Texto, Archivos, Claves, Proceso, Historial y Ajustes, con tema claro y oscuro. También incluye `cronk-cli` para usarla desde la terminal.

> Es un proyecto académico. El diseño es nuevo y nadie lo ha auditado, así que no lo uses para proteger información real.

## Cómo funciona

### 1. Matrices (asimétrico)

| | |
|---|---|
| Públicos | un primo `p`, un primo `q` de 256 bits que divide a `p + 1`, y una matriz `G` de orden `q` |
| Clave privada | un número `x` |
| Clave pública | `Y = G^x` (potencia de matrices módulo p) |
| Al cifrar | el emisor elige un `a` nuevo, envía `A = G^a` y calcula `S = Y^a` |
| Al descifrar | el receptor calcula `S = A^x`, que da lo mismo porque `(G^x)^a = (G^a)^x` |

Encontrar `x` a partir de `Y` es un logaritmo discreto. `G` sale de la *matriz compañera* de un polinomio irreducible, así que este problema es tan difícil como el logaritmo discreto en un cuerpo de `p²` elementos. Cada matriz que llega se valida: entradas en `[0, p)`, `A ≠ I`, `A^q = I` y que `A` conmute con `G`. Así nadie puede colar una matriz trampa de orden pequeño.

Perfiles incluidos:

| Perfil | p | Cuerpo | Uso |
|---|---|---|---|
| `p1536` | 1536 bits | 3072 bits | recomendado (por defecto) |
| `p1024` | 1024 bits | 2048 bits | mínimo aceptable |
| `p512` | 512 bits | 1024 bits | rápido pero inseguro: solo para demos |

### 2. Motor de rondas (simétrico)

Del secreto `S` se derivan dos claves de 128 bits: una para cifrar y otra para la etiqueta. Para eso se usa un resumen propio, construido con el mismo motor en modo Davies-Meyer, sin SHA ni HMAC. Cada bloque de 128 bits pasa por lo siguiente:

```
x ← x ⊕ K0
repetir 8 veces:
    x ← S-box en los 32 nibbles      (confusión)
    x ← H · x   sobre GF(2)           (difusión)
    x ← x ⊕ K_r                       (subclave)
```

- **S-box:** `5 3 C 4 7 0 A F B 8 9 2 E 1 D 6`. Es óptima para 4 bits: uniformidad diferencial 4, linealidad 8, grado 3 y sin puntos fijos. Puedes evaluar otra con `cronk-cli sbox evaluar "..."`.
- **H:** es una matriz binaria invertible de 128×128 generada con una semilla pública. Cada bit de entrada afecta al menos a 44 bits de salida.
- **Modo:** CBC con IV aleatorio, más una etiqueta CBC-MAC que se comprueba **antes** de descifrar. Si alguien cambia un solo byte, el descifrado se rechaza.

### Formato `.crnk`

```
"CRNK" | versión | rondas | bytes por entrada | huella de la clave (8) | A = G^a | IV (16) | cifrado | etiqueta (16)
```

El texto cifrado es el mismo contenedor en Base64 con el prefijo `CRONK1:`.

## Uso

1. **Claves:** crea tu par de claves. Exporta la pública (`.pub`) y compártela. La privada (`.priv`) se queda en tu equipo.
2. Importa las claves públicas de las personas a quienes vas a escribir y comprueba la **huella** con cada una por otro medio.
3. **Texto:** elige el destinatario, escribe y pulsa Cifrar. Si pegas un texto `CRONK1:...`, la página cambia sola a Descifrar.
4. **Archivos:** arrastra archivos de cualquier tipo y tamaño. Los `.crnk` se descifran con su nombre original.
5. **Proceso:** muestra paso a paso la última operación de texto y el ejemplo a mano con `p = 11`.

Atajos: `Ctrl+1` … `Ctrl+6` para cambiar de página y `Ctrl+Q` para salir.

### Línea de comandos

```bash
cronk-cli generar ana                         # ana.pub y ana.priv (perfil p1536)
cronk-cli cifrar bob.pub informe.pdf          # informe.pdf.crnk
cronk-cli descifrar ana.priv informe.pdf.crnk
cronk-cli cifrar-texto bob.pub "hola"         # CRONK1:...
cronk-cli descifrar-texto ana.priv "CRONK1:..."
cronk-cli demo                                # el ejemplo 2×2 módulo 11
cronk-cli sbox evaluar "5 3 C 4 7 0 A F B 8 9 2 E 1 D 6"
cronk-cli parametros 1536                     # generar un perfil nuevo
```

## Compilar

Dependencias: CMake 3.20 o superior, un compilador C++20, **GTK 4.14** o superior y **GMP**.

**Ubuntu 24.04 / Debian 13**

```bash
sudo apt install cmake ninja-build g++ pkg-config libgtk-4-dev libgmp-dev
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build        # pruebas del núcleo
./build/cronk                 # interfaz
```

**Fedora:** `sudo dnf install cmake ninja-build gcc-c++ gtk4-devel gmp-devel`
**Arch:** `sudo pacman -S cmake ninja gtk4 gmp`

**Windows (MSYS2, terminal UCRT64)**

```bash
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,gtk4,gmp}
cmake -S . -B build -G Ninja && cmake --build build
```

Para compilar solo el núcleo y la terminal, sin GTK: `-DCRONK_BUILD_GUI=OFF`.

## Publicar una versión

Las versiones salen solas con GitHub Actions:

```bash
git tag v0.1.0
git push origin v0.1.0
```

`release.yml` compila y prueba en Linux y Windows y publica un GitHub Release con:

| Archivo | Para |
|---|---|
| `cronk-X.Y.Z-x86_64.AppImage` | Linux. Necesita glibc 2.39 o superior (Ubuntu 24.04, Fedora 40 o más nuevos) |
| `cronk-X.Y.Z-windows-x64-setup.exe` | Windows. Instalador que asocia los archivos `.crnk` |
| `cronk-X.Y.Z-windows-x64-portable.zip` | Windows sin instalar |
| `SHA256SUMS.txt` | Sumas para comprobar las descargas |

Si el repositorio es público, cada archivo lleva además una atestación de procedencia, que se comprueba así:

```bash
gh attestation verify cronk-0.1.0-x86_64.AppImage --repo <dueño>/cronk
sha256sum -c SHA256SUMS.txt
```

`ci.yml` compila y ejecuta las pruebas en cada push y en cada pull request.

## Estructura

```
src/core/   núcleo sin interfaz: matrices, perfiles, claves, S-box, motor, modos, contenedor
src/cli/    cronk-cli
src/ui/     interfaz GTK 4 (clases C++ sobre la API C de GTK)
tests/      pruebas del núcleo
packaging/  .desktop, icono, AppImage, instalador de Windows
```

Tus claves están en la carpeta de datos del usuario: `~/.local/share/cronk/claves` en Linux y `%LOCALAPPDATA%\cronk\claves` en Windows. El historial guarda solo la fecha, la operación, el nombre del archivo y la clave usada, nunca el contenido.
