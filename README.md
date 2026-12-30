# T-oh-T · LV2 para S2400

Batería con corte del charles abierto al tocar el cerrado, seis osciladores para los platos 808 y disparo preciso dentro del bloque MIDI.

[Panel y prueba de escucha](docs/T-oh-T.md) · [Mediciones R1](docs/T-oh-T-resultados.txt)

> La síntesis de los platos ha cambiado. Prueba los patrones guardados en una copia del proyecto.

## Compilación e instalación

En Linux ARM64 con GNU Make, GCC, G++, pkg-config y las cabeceras de desarrollo LV2, ejecuta desde una copia limpia del repositorio

```sh
make -j1 all
```

Las carpetas `.lv2` se encuentran en la raíz del proyecto. Copia al directorio de plugins de la tarjeta la carpeta de cada plugin que quieras probar con su biblioteca `.so`, `manifest.ttl` y el otro archivo `.ttl`. Guarda la versión anterior fuera de la ruta de búsqueda para evitar duplicar la URI. Vuelve a escanear los plugins y empieza con el volumen bajo.

## Comprobaciones

Los binarios ARM64 de R1 se probaron en QEMU a 44,1 y 48 kHz. Las guías recogen los ajustes de escucha y las mediciones. Queda por comprobar el panel, el sonido y el consumo de CPU en la S2400 física.

[README de la versión anterior](https://github.com/TTplugs/T-oh-T/blob/42c11f947fba0f7f077bcd4389dd96c3fd43756c/README.md)
