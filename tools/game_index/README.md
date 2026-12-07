# Índice de rutas del juego

`object-paths-CL523335.txt` es la lista de todas las rutas de objeto `Recipe_*` y `Desc_*` del juego, sacada del
índice IoStore del servidor dedicado (`FactoryGame-LinuxServer.utoc`, CL 523335, 2026-12-07). La usa
`scripts/check_contentlib_paths.py`, que en CI comprueba que cada JSON de ContentLib apunta a recetas y objetos que
existen de verdad. Antes las rutas se adivinaban, y muchas no siguen el patrón: las estaciones de tren y las señales
están en `/Game/FactoryGame/Buildable/Factory/Train/...`, y las puertas en `/Game/FactoryGame/Recipes/Buildings/Walls/`.

## Regenerar tras una actualización del juego

En el servidor dedicado (solo lee un archivo de unos 4 MB):

```bash
cat <carpeta del servidor dedicado>/FactoryGame/Content/Paks/FactoryGame-LinuxServer.utoc \
  | python3 -I tools/game_index/utoc_paths.py /Recipe_ /Desc_ 2>/dev/null | grep '\.uasset$' \
  | sed 's#^\.\./\.\./\.\./FactoryGame/Content/#/Game/#; s#\.uasset$##' \
  | awk -F/ '{n=$NF; print $0"."n"_C"}' | LC_ALL=C sort > tools/game_index/object-paths-CL<CL>.txt
```

Añade una cabecera con `#` (CL y fecha). El comprobador usa siempre el archivo con el CL más alto.

`utoc_paths.py` lee el `.utoc` por la entrada estándar e imprime cada ruta del índice de directorios; con
argumentos, solo las que contienen alguno de ellos. No toca el `.ucas` ni necesita claves (el índice de este juego
no está cifrado).
