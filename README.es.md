<div align="center">

  <h1>
    <img src="logo.png" width="60" height="60" alt="Logo"/> 
    <br>
    KeePassXL
  </h1>

  ![Licencia](https://img.shields.io/badge/Licencia-GPL--2.0%20%2F%20GPL--3.0-blue)
  ![Plataforma](https://img.shields.io/badge/Plataforma-Windows%20%7C%20Linux-green)
  ![Estado](https://img.shields.io/badge/Estado-Fork_activo-orange)
  ![Issues](https://img.shields.io/github/issues/DevGn0m3/KeePassXL/Help%20Wanted)
  ![Se busca ayuda](https://img.shields.io/badge/se%20busca%20ayuda-colaborar-blue)
  ![Poscuántico](https://img.shields.io/badge/Poscu%C3%A1ntico-ML--KEM--1024-purple)

  [English](README.md) · **Español**
</div>



**KeePassXL** (Cross-Platform Language / Mnemonic) es un administrador de contraseñas moderno, seguro y de código abierto, que evoluciona a partir de KeePassXC. Conserva el 100 % de compatibilidad con el formato cifrado KDBX, que funciona sin conexión, y acorta la distancia entre el rigor de la criptografía y la memoria de las personas.

Los métodos Diceware tradicionales, de un solo idioma, generan palabras sueltas y sin relación, difíciles de visualizar. Eso lleva a muchos usuarios a usar menos palabras o a anotar la clave maestra. **KeePassXL incorpora un generador avanzado de frases de contraseña en varios idiomas**: permite armar plantillas que combinan vocabulario de listas independientes (por ejemplo español, inglés, alemán, quechua o náhuatl) con conectores propios, *CamelCase* y patrones de seguridad al final.

Al crear una estructura impredecible, de «entropía ciega», KeePassXL les hace frente a las amenazas actuales, incluidos los programas que prueban contraseñas con redes neuronales (como PassGAN) y los que las ordenan por probabilidad con IA, sin que la clave maestra deje de ser fácil de recordar.

---

## 🔐 Criptografía poscuántica

Una computadora cuántica lo bastante grande rompería la criptografía de clave pública que se usa hoy, como X25519 y RSA. Quien grabe el tráfico ahora podría leerlo entonces. Esto es lo que hace KeePassXL, parte por parte:

| Parte | Protección | Frente a una computadora cuántica |
|---|---|---|
| Canal entre KeePassXL y KeePassXL-Browser | X25519 **y** ML-KEM-1024 ([FIPS 203](https://csrc.nist.gov/pubs/fips/203/final)), combinados con HKDF-SHA-256 | Habría que romper los dos. Sin la parte poscuántica, la extensión no se conecta |
| Archivo de la base de datos (`.kdbx`) | AES-256, Twofish o ChaCha20, con claves de 256 bits | No usa criptografía de clave pública. El mejor ataque conocido, el de Grover, deja 128 bits |
| Contraseña maestra | Argon2id con 256 MiB en las bases nuevas, y un [informe para reforzar las anteriores](#protección-de-la-base-de-datos) | Depende de lo fuerte que sea. El [generador con plantillas](#-la-evolución-frases-de-contraseña-inteligentes) muestra los bits que quedan tras un ataque cuántico ideal |

**Qué no cubre:**
* La extensión oficial KeePassXC-Browser, que mantiene su cifrado habitual (X25519).
* Las claves de acceso (passkeys), las claves SSH y las conexiones a los sitios web: los algoritmos los elige cada sitio o servidor.
* A quien ya pueda leer la memoria de tu computadora. Eso no tiene que ver con las computadoras cuánticas: ver [Claves en memoria](#claves-en-memoria).

ML-KEM proviene de la biblioteca [Botan](https://botan.randombit.net) en el programa, y de [noble-post-quantum](https://github.com/paulmillr/noble-post-quantum) en la extensión. La forma de combinarlos es propia de KeePassXL y todavía no tuvo una auditoría independiente. **Ayuda → Acerca de** indica si tu compilación lo incluye: hace falta Botan 3.6 o posterior, y los archivos de Releases lo tienen.

---

## ⚡ La evolución: frases de contraseña inteligentes

En la pestaña **Plantilla** del generador de contraseñas (o con `keepassxl-cli template`) escribes la estructura, y KeePassXL la completa con elecciones al azar del generador del sistema operativo:

`[Word:ES:title] [Word:EN] [Word:ES]-[Pattern:dds]`

| Elemento | Produce |
|---|---|
| `[Word:ES]` | Una palabra al azar de una lista: `ES`, `EN`, `DE`, `FR`, `IT`, `PT-BR`, `CA`, `EN-ADJECTIVES`, `EN-NOUNS` o cualquiera que agregues |
| `[Word:ES:title]` | Lo mismo, con otras mayúsculas: `title`, `upper` o `lower` |
| `[Pattern:dluas]` | Un carácter por letra: dígito, minúscula, mayúscula, alfanumérico, símbolo |
| `[Any:-_.]` | Uno de esos caracteres |

* **Lenguas originarias de América:** `quechua`, `guarani`, `aymara`, `nahuatl`, `kiche`, `bororo`, `tupinamba`.
* **Lenguas antiguas:** `latin`, `ancient-greek`, `gothic`, `old-norse`, `old-english`, `akkadian`.
* **Cualquier otro idioma:** **Importar diccionario…** convierte un diccionario de Hunspell, una tabla o un texto plano, como un libro digitalizado, en una lista de palabras. Puede reducirlas a las letras a-z, para escribirlas en cualquier teclado.
* **Cálculo honesto de la entropía:** solo cuentan las elecciones al azar. Se supone que el atacante conoce la plantilla, y se descuentan las palabras que podrían quedar pegadas.
* **Referencia cuántica:** el cálculo muestra también el ataque ideal de Grover, que reduce los bits a la mitad.

### Protección de la base de datos
La IA no rompe el cifrado, pero es buena para adivinar contraseñas, porque aprende cómo las inventa la gente. **Informes → Protección** muestra cómo resistiría el archivo ante alguien que tenga una copia, y qué mejorar:

* **Costo de cada intento:** **Reforzar** pasa la base de datos a Argon2id con más memoria, que es lo que frena a las placas de video. Antes hace una copia del archivo, y después abre el nuevo para comprobarlo. Sigue siendo KDBX 4 estándar, para KeePass, KeePassXC y las apps de teléfonos, siempre que tengan esa memoria: 64 MiB, 256 MiB o 1 GiB, a elección.
* **Contraseña maestra:** la escribes, y KeePassXL busca nombres, fechas, palabras de cualquiera de sus listas, letras cambiadas («C0ntr4s3ña») y filas del teclado. No la guarda ni sale de tu computadora.
* **Segundo factor:** si hay un archivo de clave o una llave física.
* Cuando eliges una contraseña maestra que parece inventada, ofrece en su lugar una frase al azar.
* **Kit de emergencia:** una hoja para imprimir con los pasos para abrir la base de datos, para alguien de tu confianza o para ti. La contraseña no está en el archivo: hay renglones para escribirla a mano.
* **Límites:** una oración de palabras comunes que inventaste recibe más bits de los que merece. Las copias hechas antes de reforzar mantienen la protección anterior, así que conviene borrarlas cuando todo funcione.

### Claves en memoria
* El hash de la contraseña maestra, el archivo de clave y la clave de la base de datos se guardan combinados (XOR) con una máscara al azar que cambia en cada uso. Las dos partes están en zonas de memoria separadas y bloqueadas.
* Las copias temporales de esas claves se borran apenas se usan. En Linux también se borra todo lo que el proceso libera. En Windows, todo lo que libera Qt.
* Una prueba recorre la memoria del propio proceso, y falla si encuentra la contraseña maestra o esas claves, con la base de datos abierta o cerrada.
* Las contraseñas, los atributos adicionales, las claves TOTP y los adjuntos de los apuntes también están enmascarados, y solo existen en claro mientras se usan.
* **Límites:** los títulos, usuarios, URL y notas están en claro mientras la base de datos está desbloqueada. Un atacante que pueda leer toda la memoria y conozca KeePassXL puede reconstruir una clave enmascarada.

### Quién puede conectarse como navegador
Un programa que copie las claves de la extensión desde el perfil del navegador podría pedirle contraseñas a KeePassXC. KeePassXL comprueba, además, qué programa abrió la conexión:

* Los navegadores conocidos, instalados donde solo puede escribir un administrador, se conectan sin preguntar. En Windows también se comprueba su firma digital.
* Cualquier otro espera a que elijas **Bloquear**, **Permitir esta vez** o **Permitir siempre**. Si un programa permitido se reemplaza por otro, se vuelve a preguntar.
* Para desactivarlo u olvidar los programas permitidos: **Configuración → Integración con navegadores → Avanzado**.
* **Límites:** no puede detectar código inyectado en el propio navegador. En macOS todavía no está disponible.

### Duplicados
**Informes → Duplicados** encuentra los accesos repetidos, como los que quedan al importar desde Firefox, Chrome y Android:

* **Idénticos:** mismo sitio, usuario y contraseña, y nada se contradice. Se pueden fusionar todos juntos.
* **Mismo acceso, con diferencias:** otro subdominio, app, notas, título... Muestra qué haría la fusión.
* **Conflictos:** mismo sitio y usuario, pero otra contraseña, TOTP o clave de acceso. Eliges cuál conservar.

La fusión agrega a un apunte lo que solo tienen los demás, y los envía a la papelera. Antes de la primera se hace una copia de la base de datos. Las carpetas compartidas con KeeShare quedan afuera.

KeePassXL-Browser usa las mismas reglas, así que solo ofrece guardar accesos que todavía no están guardados.

### Cuentas viejas
**Informes → Cuentas viejas** revisa los sitios de tus accesos, de a pocos, y los ordena:

* **Ya no existen:** sin dirección, o con un dominio que no tiene dueño.
* **Sospechosos:** el dominio está en venta, o se registró después de que guardaras el acceso. No escribas ahí tu contraseña.
* **Para revisar:** llevan a otra empresa, tienen un certificado no válido, no responden...

Se conecta a la página de inicio de cada sitio, sin cookies, y le pregunta la fecha del dominio a su registro (RDAP). Nunca se envían usuarios, contraseñas ni direcciones completas, pero tu red y esos servicios pueden ver por qué sitios preguntas. No inicia sesión por su cuenta: le daría contraseñas viejas a quien sea hoy el dueño del dominio, y los sitios no distinguen una cuenta cerrada de una contraseña equivocada.

### Apariencia
**Ver → Apariencia** tiene seis diseños, oscuros y claros, y permite elegir las tipografías y los iconos. Las tipografías y los iconos que agregues quedan en tu carpeta de configuración. Las colecciones como Font Awesome Pro se pueden usar, pero no redistribuir, así que no forman parte de KeePassXL.

### Extensión para el navegador
KeePassXL-Browser es la extensión propia de KeePassXL, con el [canal poscuántico](#-criptografía-poscuántica). La oficial, KeePassXC-Browser, también funciona, con su cifrado habitual.

* **Chrome, Edge, Brave y Vivaldi:** descarga el ZIP *chromium* de [Releases](https://github.com/DevGn0m3/KeePassXL/releases), descomprímelo, abre `chrome://extensions`, activa el **Modo de desarrollador** y elige **Cargar descomprimida**.
* **Firefox:** abre el archivo *firefox.xpi* de Releases. Si no hay ninguno, Mozilla no firmó esa versión, y el ZIP solo se puede cargar de forma temporal, desde `about:debugging`.
* Su código y cómo compilarla están en [browser-extension](browser-extension).

### Junto a KeePassXC
Se pueden tener los dos instalados. KeePassXL tiene su propia configuración, y copia la de KeePassXC la primera vez que se ejecuta. La extensión oficial solo puede comunicarse con uno: se queda con KeePassXC si ya estaba, salvo que lo cambies en **Configuración → Integración con navegadores → Avanzado**.

### Descarga
En [Releases](https://github.com/DevGn0m3/KeePassXL/releases) hay un instalador para Windows, un ZIP portable y una AppImage para Linux. Todavía no están firmados con un [certificado](CODE_SIGNING.md), así que Windows puede mostrar una advertencia. Para comprobar que un archivo se compiló aquí, a partir del código público:

`gh attestation verify <archivo> --repo DevGn0m3/KeePassXL`

---

## Funciones

KeePassXL hereda todas las funciones de KeePassXC, probadas y listas para el uso diario, y concentra su desarrollo propio en las mejoras de esta página.

### Principales
* **Formato estable:** crea, abre y guarda bases de datos en el formato estándar KDBX (compatible con KeePass, KeePassXC, Strongbox y KeePassDX).
* **Generador avanzado de contraseñas y frases**, con varios diccionarios y plantillas.
* **Claves enmascaradas en memoria:** la clave de la base de datos nunca se guarda en claro mientras está abierta. Ver [Claves en memoria](#claves-en-memoria).
* **Canal poscuántico con el navegador:** X25519 y ML-KEM-1024 juntos. Ver [Criptografía poscuántica](#-criptografía-poscuántica).
* **Primero lo local:** funciona sin conexión, y tú decides dónde guardar la base de datos cifrada, desde un disco local hasta una nube propia.
* **Integración con navegadores:** Google Chrome, Mozilla Firefox, Microsoft Edge, Chromium, Vivaldi, Brave y Tor Browser, incluidas las claves de acceso (passkeys).
* **Llaves físicas:** autenticación por desafío y respuesta con YubiKey y OnlyKey.
* **Migración:** importa desde CSV, 1Password, Bitwarden, Proton Pass y formatos anteriores.

### Avanzadas
* **Integración con el sistema:** agente SSH y Secret Service de FreeDesktop.org (para reemplazar a Gnome Keyring, por ejemplo).
* **Línea de comandos:** acceso completo a la base de datos con `keepassxl-cli`.
* **Informes:** estado de las contraseñas, consulta a HIBP (Have I Been Pwned) y estadísticas.
* **Cifrados a elección:** AES-256, Twofish y ChaCha20.

---

## 🛠️ Compilar y colaborar

KeePassXL está escrito en **C++ (Qt)**, sobre una arquitectura multiplataforma.

### Hoja de ruta y ayuda de la comunidad
El desarrollo se hace sobre todo en Windows. Es un fork pensado para la comunidad, sin restricciones rígidas.
* **Si programas en C++ / Qt (sobre todo en Linux o macOS):** buscamos colaboradores para mejorar el generador con plantillas y mantener los paquetes (.deb, Flatpak, .dmg).
* Para compilar el programa a partir del código, consulta la guía [Build and Install](./INSTALL.md) (en inglés).

En la [lista de issues](https://github.com/DevGn0m3/KeePassXL/issues), la etiqueta **«Help Wanted»** muestra en qué puedes ayudar.

---

### Actualizar desde KeePassXC
KeePassXL comparte el historial de git con KeePassXC, así que las actualizaciones son fusiones comunes:

* Todos los lunes, una GitHub Action fusiona la última versión estable de KeePassXC, la compila, ejecuta las pruebas y abre un pull request con las novedades, separadas en seguridad, correcciones y funciones. Nada llega a `master` hasta que alguien lo decide.
* Para adoptar todo, fusiónalo con **Create a merge commit**, nunca con squash ni rebase. Para adoptar solo algunos cambios, usa `git cherry-pick -x`.
* `utils/xl-sync.sh --report` muestra la misma lista en cualquier momento.
* Para hacerlo a mano: `utils/xl-sync.sh`.

El código propio de KeePassXL está en `src/xl/` y `tests/xl/`, que no existen en el proyecto original. Las pocas líneas que lo conectan con los archivos originales están marcadas con `KPXL-HOOK`, y tanto el script como las pruebas fallan si una actualización pierde alguna.

---

## IA generativa e integridad del código

La IA generativa es parte habitual del desarrollo actual. Se aceptan contribuciones hechas con asistentes de IA o agentes automáticos, siempre que pasen por nuestro proceso de revisión. **Todo pull request automático o hecho con IA debe indicarlo de forma clara en su descripción.** La seguridad y la revisión rigurosa del código no se negocian.

---

## Seguridad, privacidad y firma del código

Estos documentos están en inglés:

* [Seguridad](SECURITY.md): cómo informar una vulnerabilidad en privado, y qué puede y qué no puede proteger este programa.
* [Política de privacidad](PRIVACY.md): a qué se conecta, y cuándo.
* [Política de firma del código](CODE_SIGNING.md): quién aprueba las versiones, y cómo comprobarlas.

---

## Licencia

KeePassXL es software libre, impulsado por la comunidad, bajo la licencia **GPL-2 o GPL-3**. Según sus términos de copyleft, este código seguirá siendo abierto, libre y accesible para todos. Los detalles de las licencias de los archivos de terceros están en [COPYING](./COPYING).
