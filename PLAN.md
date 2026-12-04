# Plan del cifrado asimétrico con matrices

29 nov 2026 · Gremm · Documento vivo: https://claude.ai/artifact/AtQ3fBNcPkVciDRih66EC3

## Resumen

**PyCronk-MX** (nombre provisional) es un cifrado asimétrico propio en tres capas. Primero, un intercambio de claves con potencias de una matriz n×n mod p. Segundo, una capa de bits con 16 rondas (S-box, matriz binaria estilo Hill y subclave), encadenada en modo CBC con un nonce. Tercero, una etiqueta propia (CBC-MAC) que detecta cualquier cambio. Cifra mensajes y archivos por igual, porque todo se procesa como bits.

- **Lo propio:** el grupo de matrices, la capa de rondas, la forma de combinarlas, el formato del contenedor y el nombre.
- **De dónde sale la seguridad:** del logaritmo discreto en un cuerpo de pⁿ elementos, un problema estudiado desde hace décadas. No usa SHA-256 ni HMAC: claves, cifrado y autenticación salen de un único motor de rondas propio.
- **Entregables:** prototipo en Python con CLI, pruebas, ejemplo a mano y diagrama.

```
 Clave de Bob        Alicia (emisora)       Secreto común        Derivar claves
 B = Gᵇ mod p   -->  a nueva; envía A = Gᵃ --> S = Bᵃ = Aᵇ  -->  resumen propio
                                                                      |
                              +----------------------+----------------+  K_cif y K_mac
                              v                      v                v
 Mensaje o archivo  -->  Encadenar (CBC)  -->    16 rondas     -->  Contenedor
 bloques de 128 bits     ⊕ bloque previo o IV    S-box, H, ⊕ K_r    A, IV + CBC-MAC
```

Arriba, las matrices producen el secreto común S. Abajo, las claves que tu motor de rondas saca de S cifran y autentican los bits del mensaje.

## 1. Parte asimétrica: Diffie-Hellman con matrices n×n

El secreto compartido es la matriz S = G^(ab): Alicia la obtiene como B^a y Bob como A^b, sin enviarla nunca.

```
S = B^a = (G^b)^a = G^(ab) = (G^a)^b = A^b  (mod p)
```

**Parámetros públicos** (se generan una vez y van dentro de la clave pública):

1. Un primo **p** y el tamaño **n**.
2. Un polinomio f(x) irreducible de grado n sobre Z_p. Su matriz compañera C hace que las potencias de C se comporten como los elementos de un cuerpo de pⁿ elementos.
3. Un primo grande **q** que divide a pⁿ − 1 (se busca entre los factores del polinomio ciclotómico Φₙ(p)). Luego **G = C^((pⁿ−1)/q)**, que tiene orden exactamente q. Si el orden de G no tuviera un primo grande, el ataque de Pohlig-Hellman lo rompería por partes.
4. Opcional: publicar G' = P·G·P⁻¹ con P aleatoria, para que G no tenga la forma compañera a la vista. Es solo presentación, no añade seguridad.

**Claves:**

- **Bob:** clave privada b, al azar en [2, q−1]. Clave pública B = G^b mod p.
- **Alicia, en cada mensaje:** a nueva al azar. Envía A = G^a y calcula S = B^a.
- **Bob al recibir:** S = A^b.
- Las potencias se calculan con exponenciación rápida (square-and-multiply): unas 2·log₂ q multiplicaciones de matrices.

**Validaciones al recibir A** (si falla una, se rechaza el mensaje):

- Que sea una matriz n×n con entradas en [0, p).
- Que A ≠ I y A^q = I, es decir, que esté en el subgrupo correcto. Esto evita ataques de subgrupo pequeño.
- Que A·G = G·A, una comprobación barata de que A es potencia de G.

**Tamaños:**

| Perfil | n | p | pⁿ | Uso |
| --- | --- | --- | --- | --- |
| A mano | 2 | 11 | 121 | Ejemplo de la exposición, se rompe al instante |
| Pruebas | 4 | 64 bits | 256 bits | Tests rápidos, inseguro |
| Recomendado | 4 | 768 bits | 3072 bits | Uso del prototipo |
| Alternativo | 8 | 384 bits | 3072 bits | Más matrices; ver límites |

Con el perfil recomendado, A ocupa 16 × 96 = 1 536 bytes.

## 2. Derivación de claves sin SHA-256: resumen propio

Las claves salen de S usando tu propio motor de rondas (sección 3) como función resumen. Así el esquema no depende de ningún algoritmo externo.

1. **Resumen propio R** (construcción Davies-Meyer): se parte de un valor inicial fijo h₀. Los números de S, A y B se cortan en trozos de 128 bits t₁, t₂, …, y cada trozo se usa como clave para cifrar el resumen anterior, al que luego se suma:

   ```
   h_j = E_{t_j}(h_{j-1}) ⊕ h_{j-1}
   ```

   El último h es el resumen. La suma final con h_{j−1} es lo que impide deshacerlo descifrando.
2. **Clave maestra:** K = R(S ‖ A ‖ B). Al incluir A y B, la clave queda atada a esta conversación.
3. **Dos claves de trabajo:** K_cif = E_K(1) y K_mac = E_K(2), es decir, la clave maestra cifra dos constantes distintas.
4. **Nonce o vector de inicialización (IV):** 128 bits aleatorios por mensaje. Viaja en claro y hace que el mismo mensaje nunca se cifre igual.

## 3. Motor de rondas y modo CBC

Un único motor E_K cifra bloques de 128 bits y se usa para todo: cifrar el mensaje, derivar las claves y autenticar.

**Motor E_K, 16 rondas.** Primero x = x ⊕ K₀. Luego, en cada ronda r de 1 a 16:

- **Sustituir:** tu S-box de 4 bits se aplica a cada uno de los 32 nibbles. Es la parte no lineal.
- **Mezclar:** x = H·x mod 2, con H una matriz binaria 128×128 invertible. Es la difusión, como en Hill.
- **Subclave:** x = x ⊕ K_r.

Como en AES, la S-box y H son públicas y solo las subclaves son secretas (principio de Kerckhoffs). **Subclaves:** K₀ es la clave del motor y cada una sale de la anterior con una ronda pública, K_r = H·S(K_{r−1}) ⊕ c_r. Las constantes c_r son distintas en cada ronda para que las subclaves no se repitan.

**Modo CBC (encadenamiento):** c₀ = IV y c_i = E_{K_cif}(m_i ⊕ c_{i−1}). Para descifrar, m_i = D(c_i) ⊕ c_{i−1}, donde D hace las rondas al revés: ⊕ K_r, luego H⁻¹ y luego la S-box inversa. Cada bloque del mensaje pasa por H dentro de las rondas, y el encadenamiento hace que dos bloques iguales salgan distintos.

**H (pública, se elige una vez):** se generan matrices binarias desde una semilla pública hasta que una sea invertible mod 2 (cerca del 29 % lo son). Se exige que cada bit de entrada afecte a muchos bits de salida. H⁻¹ sale por eliminación de Gauss.

**S-box propia:** la diseñas tú y la evalúa un script. Para 4 bits, lo óptimo es uniformidad diferencial 4, linealidad 8 y ningún punto fijo. La de PRESENT sirve solo como referencia para comparar.

**Relleno:** el último bloque se completa al estilo PKCS#7, con entre 1 y 16 bytes cuyo valor es la cantidad añadida.

**Rendimiento:** H y H⁻¹ se precalculan como 16 tablas de 256 entradas. Estimado para Python: unos segundos por MB.

**Por qué 16 rondas:** sin SHA-256, toda la parte simétrica depende de este motor, así que conviene margen. Sin S-box, H es lineal y se despeja con unos pocos pares de mensaje y cifrado conocidos. Las rondas con S-box lo impiden.

## 4. Autenticación propia (CBC-MAC) y formato del contenedor

La etiqueta es un CBC-MAC con tu motor y la clave K_mac. Se cifra en cadena la longitud, la cabecera, A, el IV y el cifrado, y el último bloque es la etiqueta de 128 bits. Empezar por la longitud evita el ataque de extensión típico del CBC-MAC. Se verifica antes de descifrar y en tiempo constante: si cambió un bit o la clave es otra, se rechaza.

| Campo | Tamaño (bytes) | Contenido |
| --- | --- | --- |
| Marca | 4 | "PCMX" |
| Versión | 1 | 1 |
| n | 1 | Tamaño de la matriz |
| Tamaño de p | 2 | Bytes por entrada de matriz |
| Huella | 8 | Resumen propio R de la clave pública de Bob, recortado |
| A | n² × bytes de p | 1 536 en el perfil recomendado |
| IV | 16 | Aleatorio |
| Cifrado | múltiplo de 16 | Nombre de archivo (2 + k) + datos + relleno |
| Etiqueta | 16 | CBC-MAC de todo lo anterior |

Con el perfil recomendado, el contenedor ocupa unos 1 600 bytes más que el mensaje. Los mensajes se muestran en Base64 y los archivos se guardan como .pcmx. Las claves se guardan en JSON: la pública lleva p, n, q, G y B, y la privada añade b.

## 5. Ejemplo a mano (2×2 mod 11 y bloque de 4 bits)

Este es el ejemplo de la exposición. Todos los números están verificados con Python, y con parámetros tan pequeños se rompe al instante.

**Intercambio de claves** con p = 11 y G = [[0,1],[3,1]], que tiene orden 120:

1. Alicia elige a = 2 y calcula G² = [[0·0+1·3, 0·1+1·1], [3·0+1·3, 3·1+1·1]] = **[[3,1],[3,4]]**. Eso es A, lo que envía.
2. Bob tiene b = 3 y su clave pública es B = G³ = **[[3,4],[1,7]]**.
3. Alicia calcula B² y Bob calcula A³. Los dos obtienen **S = [[2,7],[10,9]]** (mod 11).

**Capa de bits** en miniatura: bloque de 4 bits, una sola ronda, la S-box de PRESENT, H = [[1,1,0,1],[0,1,1,0],[0,0,1,1],[1,0,0,1]] (invertible mod 2) y subclave K = 0110.

| Paso | Operación | Bits |
| --- | --- | --- |
| Mensaje | — | 1011 |
| Encadenar | ⊕ IV 0110 | 1101 |
| Sustituir | S(D) = 7 | 0111 |
| Mezclar | H·x mod 2 | 0001 |
| Subclave | ⊕ 0110 | **0111** (cifrado) |

Para descifrar, Bob hace 0111 ⊕ 0110 = 0001. Luego H⁻¹ da 0111 y la S-box inversa da 1101. Por último, 1101 ⊕ 0110 = **1011**, el mensaje original.

## 6. Fases de implementación

Son seis fases en orden, cada una con sus pruebas antes de pasar a la siguiente.

1. **Matrices mod p:** multiplicación, identidad, exponenciación rápida y comprobación de orden.
2. **Parámetros:** búsqueda de p, del polinomio irreducible f, de q y de G, para los perfiles "a mano", "pruebas" y "recomendado". Los parámetros recomendados se generan una vez y se guardan, porque buscarlos tarda.
3. **Intercambio:** generar claves, encapsular con a nuevo, decapsular y validar A.
4. **Capa de bits:** matrices binarias, eliminación de Gauss, H y H⁻¹ en tablas, S-box, 16 rondas, modo CBC y relleno. Se añade el script que evalúa tu S-box.
5. **Resumen propio, claves, CBC-MAC y contenedor:** cifrar y descifrar bytes arbitrarios.
6. **CLI y documentación:** comandos generar, cifrar, descifrar, cifrar-texto, descifrar-texto y demo (el ejemplo paso a paso), el README en español y el diagrama del flujo.

**Entregables:** pycronk_mx.py, test_pycronk_mx.py, evaluar_sbox.py, README.md y diagrama-pycronk-mx.png.

## 7. Pruebas y evaluación de seguridad

Las pruebas comprueban que funcione y además miden las propiedades que se esperan de un cifrado. Los resultados sirven como evidencia en la exposición.

| Prueba | Qué comprueba | Resultado esperado |
| --- | --- | --- |
| Grupo | G tiene orden q, y las potencias conmutan | G^q = I |
| Intercambio | Alicia y Bob obtienen la misma S | Iguales en los 3 perfiles |
| Ida y vuelta | Cifrar y descifrar de 0 a 100 000 bytes, texto y archivos | Idénticos |
| Rondas | H·H⁻¹ = I, la S-box es biyectiva y cada ronda se deshace | Reversible |
| Avalancha | Cambiar 1 bit del mensaje o de S cambia la salida del motor y del resumen | Cerca del 50 % de bits cambiados |
| S-box | Uniformidad diferencial y linealidad | 4 y 8 (óptimo para 4 bits) |
| Integridad | Modificar cualquier byte del contenedor, o usar otra clave | Rechazado |
| Validación | A fuera del subgrupo, o A = I | Rechazado |
| Nonce | El mismo mensaje cifrado dos veces | Cifrados distintos |

**Demos de ataque** para la exposición:

- **Parámetros chicos:** con p = 11 se prueban los 120 exponentes y se recupera b al instante. Muestra por qué p debe ser grande.
- **Solo H, sin S-box ni flujo:** con 128 pares de mensaje y cifrado conocidos se despeja H por álgebra lineal. Muestra por qué hace falta la S-box.
- **Conjugación:** la idea descartada se rompe con un sistema lineal. Muestra por qué se eligieron potencias y no conjugación.

## 8. Límites y decisiones pendientes

Es un prototipo para aprender y exponer. Puede defenderse como "apoyado en un problema difícil conocido", pero no está auditado ni sirve para proteger datos reales.

- **Las matrices no suman seguridad por sí solas.** El problema equivale al logaritmo discreto en un cuerpo de pⁿ elementos. Una matriz más grande ayuda solo porque agranda ese cuerpo.
- **Matrices grandes con p pequeño se debilitan.** Para p de tamaño medio existen ataques especiales (variantes de la criba de cuerpos de números). Por eso el perfil recomendado es n = 4 con p de 768 bits, y el de 8×8 queda como alternativo.
- **No resiste computadoras cuánticas.** El algoritmo de Shor resuelve el logaritmo discreto.
- **Python no es de tiempo constante.** Un atacante que mida tiempos en el mismo equipo podría sacar información.
- **Esquema nuevo = sin revisión externa.** Ahora todo lo simétrico (resumen, cifrado y autenticación) depende de tu motor de rondas. Es la parte más arriesgada, y por eso lleva 16 rondas y pruebas de avalancha y de S-box. Los números aleatorios (b, a y el IV) vienen del generador del sistema operativo.

**Decisiones pendientes:**

- [ ] Nombre definitivo (PyCronk-MX es provisional)
- [ ] Perfil por defecto: 4×4 con p de 768 bits, u 8×8
- [ ] S-box: la tuya (si pasa la evaluación) o la de PRESENT
- [ ] Número de rondas: 16 propuesto
- [ ] Integrarlo en PyCronk o dejarlo como herramienta aparte
