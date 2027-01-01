Vuelve a arrancar en procesadores sin AVX2 y suma lo que hace falta todos los días: perfiles, atajos propios y prueba antes de transmitir.

> **Procesadores anteriores a Haswell:** el cierre con 0xC000001D está corregido y comprobado en procesadores emulados. Falta confirmarlo en una PC real.

**Arreglos**

- Al cerrarse una ventana capturada, ya no aparece otra del mismo programa. Tampoco se pasa a la pantalla principal si se desconecta un monitor.
- Un proyecto dañado ya no pisa las escenas buenas. Se abre la copia de la sesión anterior.
- Las letras del teclado solo se consultan con Ctrl, Alt o Windows apretados.

**Novedades**

- Atajos personalizables y perfiles de grabación, transmisión y video vertical.
- Prueba antes de transmitir, panel de rendimiento y primeros pasos con un clip de diez segundos.
- Desfase de audio, corrección de color, texto con borde, fondo y movimiento, grupos y posición exacta.

**Si no arranca:** abrí `Diagnose.cmd` y adjuntá `bloodstream-diagnosis.txt` en un [issue](https://github.com/facuuurz/Bloodstream/issues).

El programa no está firmado y algunos antivirus pueden dar un aviso genérico. Compará el ZIP con `SHA256SUMS.txt` antes de abrirlo. El detalle completo está en [CHANGELOG.md](https://github.com/facuuurz/Bloodstream/blob/main/CHANGELOG.md).
