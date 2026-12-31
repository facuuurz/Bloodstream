Arregla las grabaciones que tenían sonido pero no imagen, y los streams sin imagen ni sonido.

> **Confirmado en una PC con placa AMD Radeon.** Sigue pendiente de confirmar en placas NVIDIA e Intel.

**La causa:** el driver de AMD informaba una cabecera que no correspondía a su propio video, y la versión anterior le creía al driver. Sin la cabecera correcta, los reproductores no podían leer la imagen.

**Qué cambia**

- La cabecera del video y los cuadros clave salen del video mismo, no de lo que informa el driver.
- Cada encoder se prueba antes de usarlo. Si entrega video negro, ilegible o nada, se usa el siguiente y aparece un aviso.
- "Live" aparece recién cuando salió el primer cuadro clave.
- Los streams a Twitch respetan su máximo: 6000 kb/s de video y 160 de audio.
- La barra de estado muestra el encoder que está en uso.

**Cómo comprobarlo en tu PC**

Extraé el ZIP, abrí PowerShell en esa carpeta y ejecutá:

```powershell
& "./Bloodstream.exe" doctor | Out-Host
```

Prueba cada encoder y guarda `bloodstream-doctor.txt`, un informe sin claves, direcciones ni nombres de ventanas. Si algo falla, adjuntalo en un [issue](https://github.com/facuuurz/Bloodstream/issues).

El programa no está firmado, así que Windows puede mostrar una advertencia. `SHA256SUMS.txt` sirve para verificar la descarga. El detalle completo está en [CHANGELOG.md](https://github.com/facuuurz/Bloodstream/blob/main/CHANGELOG.md).
