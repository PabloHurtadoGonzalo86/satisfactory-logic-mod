# CircuitryIronOre (nombre provisional)

Mod de solo ContentLib: todas las piezas de **Circuitry** (`FicsitWiremod`) cuestan **1 Iron Ore** y su hito del HUB
(Tier 1, «Circuitry») cuesta **50 Iron Ore** (en Circuitry 14.1.65 eran 100 Iron Plate + 50 Iron Rod). No incluye
ningún archivo de Circuitry: solo 218 parches de receta y 1 de esquema.

```sh
python3 -I packs/CircuitryIronOre/build_pack.py --check   # escribe build/CircuitryIronOre.zip
```

El zip trae `Windows/`, `WindowsServer/` y `LinuxServer/` en la raíz, que es lo que pide ficsit.app para un mod de
ContentLib ([ContentLib, «Publish your Mod»](https://docs.ficsit.app/contentlib/latest/Tutorials/PublishMod.html)).
No hace falta Unreal Engine.

## Qué está comprobado (7-dic-2026, servidor dedicado CL 523335)

- Instalado como mod en `FactoryGame/Mods/CircuitryIronOre` sin ningún parche en `Configs`: SML lo carga
  (`CircuitryIronOre: 1.0.0`), ContentLib lee los 218 archivos, y los costes en vivo del servidor (Ficsit Remote
  Monitoring, `/getSchematics`) dan el hito en 50 Iron Ore y las 214 recetas que desbloquea, solo Iron Ore.
- En el cliente Windows **no** está probado todavía.

## Publicarlo en ficsit.app

Lo tiene que hacer el titular de la cuenta ([guía oficial](https://docs.ficsit.app/satisfactory-modding/latest/UploadToSMR.html)):

1. Entrar en <https://ficsit.app> con GitHub.
2. *Mods → New Mod*. La **referencia del mod no se puede cambiar nunca**: tiene que coincidir con el nombre del
   `.uplugin`. Si se elige otra distinta de `CircuitryIronOre`, se cambia `REFERENCE` en `build_pack.py` y se
   vuelve a generar el zip.
3. Rellenar la sección de transparencia sobre IA que exige la
   [política de contenido](https://ficsit.app/content-policy): los parches y el script se generaron con ayuda de
   Claude (Anthropic).
4. Subir al menos una captura.
5. *New Version*: subir `build/CircuitryIronOre.zip`. ficsit.app debe mostrar los destinos LinuxServer, Windows y
   WindowsServer y las dependencias SML `^3.12.1`, ContentLib `^1.10.0` y FicsitWiremod `^14.1.65`.

Circuitry no tiene licencia publicada ni texto de permisos. Como cortesía conviene avisar a su autor
(Discord enlazado en su página de ficsit.app) antes de publicar un parche de su mod.

## Si Circuitry cambia

Si una versión nueva de Circuitry añade o renombra recetas, hay que regenerar `circuitry-recipes.txt` desde su
paquete y volver a construir. Los parches de recetas que no existen solo producen un error en el log de ContentLib.
