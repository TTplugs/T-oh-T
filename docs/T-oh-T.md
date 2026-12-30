# T-oh-T · R1 para S2400

Batería con corte del charles abierto al tocar el cerrado, seis osciladores para los platos 808 y disparo preciso dentro del bloque MIDI.

[Compilación e instalación](../README.md) · [Mediciones R1](T-oh-T-resultados.txt)

## Escucha comparativa

1. **Hi-hat**. Toca 42 y 46 con la misma velocidad. Después dispara 46 y a continuación 42. El cerrado recorta la cola abierta con una caída rápida. Compara los dos valores de Model y recorre HatDec y HatTon.
2. **Bombo**. Toca 36 alternando velocidades 32 y 127. En 808 escucha el resonador excitado por impulso. En 909 escucha el barrido de tono. Prueba KikDec y KikDrv a igual volumen. Accent refuerza el ataque de los golpes fuertes según Vel.
3. **Platos**. Alterna 42, 46 y 49. En 808 comparten seis osciladores de pulsos de fase libre con filtrado. En 909 los primeros 96 ms a velocidad nominal usan transitorios originales sintetizados a 24 kHz y cuantizados a seis bits, con transición a la cola sintetizada. Tune modifica la velocidad de lectura.
4. **Palmas**. Toca 39 y ajusta ClpDec. Escucha las tres ráfagas iniciales y la cola. Comprueba el espacio entre ráfagas al cambiar de máquina.
5. **Patrón completo**. Añade 38 (caja), 45 (tom), 37 (aro) y 56 (cencerro). Comprueba que se conservan los mandos al guardar y volver a abrir el proyecto.

### Ajustes de partida

- **808 Rooted** con Model 0, KikDec 0,68, Snappy 0,40, Tone 0,48 y Limit 0,44.
- **909 Punch** con Model 1, KikDrv 0,60, Snappy 0,62, Click 0,56 y Limit 0,58.

## Páginas previstas

| Página | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| 1 | Model | Master | Smooth | Tune |
| 2 | KikDec | KikDrv | Snappy | SnrDec |
| 3 | ClpDec | HatDec | HatTon | TomDec |
| 4 | TomTun | CymDec | RimDec | CowDec |
| 5 | Accent | Vel | Tone | NColor |
| 6 | Click | Width | Limit | Trim |

## Pruebas

Dos compilaciones ARM64 idénticas. Linux bajo QEMU a 44,1 y 48 kHz. En 56 casos, la señal comenzó en la muestra programada, la 63. En la prueba de corte se disparó 42 tras 2.560 muestras de la nota 46. Midiendo la energía estéreo en las muestras 8.192 a 11.263 de la captura a 48 kHz, el descenso respecto al abierto solo fue de 26,38 dB en 808 y de 28,71 dB en 909. La prueba de fallo de reserva y reintento pasó en la copia instrumentada.

Los sonidos se diseñaron por síntesis propia. Faltan la comparación con las máquinas originales y la validación del panel, el sonido y el consumo de CPU en la tarjeta física. La tabla de ataques requiere 6.912 bytes por instancia. El compilador avisó sobre paréntesis en las cabeceras LV2.

Base [TTplugs/T-oh-T](https://github.com/TTplugs/T-oh-T/tree/42c11f947fba0f7f077bcd4389dd96c3fd43756c).
