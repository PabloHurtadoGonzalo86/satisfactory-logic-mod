# CircuitryIronOre

**English.** [Circuitry: Iron Ore Recipes](https://ficsit.app/mod/CircuitryIronOre) is a small companion mod for
**Circuitry** (`FicsitWiremod`). Every Circuitry piece costs **1 Iron Ore** and its HUB milestone (Tier 1, "Circuitry") costs
**50 Iron Ore**. It contains only ContentLib recipe and milestone patches, and no files from Circuitry. Install it from
ficsit.app or the Satisfactory Mod Manager.

**Español.** El resto de esta página, con los detalles para mantener el mod, está en español.

**Publicado:** <https://ficsit.app/mod/CircuitryIronOre> (nombre «Circuitry: Iron Ore Recipes», versión 1.0.0,
7-dic-2026, aprobado y público). La referencia `CircuitryIronOre` es definitiva: ficsit.app no deja cambiarla.

Mod de solo ContentLib: todas las piezas de **Circuitry** (`FicsitWiremod`) cuestan **1 Iron Ore** y su hito del HUB
(Tier 1, «Circuitry») cuesta **50 Iron Ore** (en Circuitry 14.1.65 eran 100 Iron Plate + 50 Iron Rod). No incluye
ningún archivo de Circuitry: solo 218 parches de receta y 1 de esquema.

```sh
python3 -I packs/CircuitryIronOre/build_pack.py --check   # escribe build/CircuitryIronOre.zip
python3 -I packs/CircuitryIronOre/make_logo.py            # regenera logo.png (necesita Pillow)
```

El zip trae `Windows/`, `WindowsServer/` y `LinuxServer/` en la raíz, que es lo que pide ficsit.app para un mod de
ContentLib ([ContentLib, «Publish your Mod»](https://docs.ficsit.app/contentlib/latest/Tutorials/PublishMod.html)).
No hace falta Unreal Engine. `logo.png` es un dibujo original (un trozo de mena con pistas de circuito) generado
por `make_logo.py`.

## Qué está comprobado (7-dic-2026, servidor dedicado CL 523335)

- Instalado como mod en `FactoryGame/Mods/CircuitryIronOre` sin ningún parche en `Configs`: SML lo carga
  (`CircuitryIronOre: 1.0.0`), ContentLib lee los 218 archivos, y los costes en vivo del servidor (Ficsit Remote
  Monitoring, `/getSchematics`) dan el hito en 50 Iron Ore y las 214 recetas que desbloquea, solo Iron Ore.
- Tras subirlo, la API de ficsit.app (`getModByReference`) lo da como aprobado, visible y con los destinos
  Windows, WindowsServer y LinuxServer.
- En el cliente Windows **no** está probado todavía.

## Ficha en ficsit.app

Toda la información pública del mod va **en inglés**.

- Uso de IA declarado: `ai_usage`. Los parches y los scripts se hicieron con ayuda de Claude (Anthropic); ni el
  arte, ni las traducciones, ni nada en tiempo de ejecución usa IA.
- Red: no se conecta a redes externas.
- Etiqueta: `contentlib`.
- Código: <https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod>.
- La ficha no tiene campo de capturas: solo admite imágenes enlazadas dentro de la descripción en Markdown.

## Publicar una versión nueva

1. Subir `Version` y `SemVersion` en `build_pack.py` (`VERSION`) y regenerar el zip con `--check`.
2. En ficsit.app, con la sesión del propietario: *Nueva versión* → subir `build/CircuitryIronOre.zip` → lista de
   cambios en inglés → *Crear*. La página debe mostrar los tres destinos y las dependencias SML `^3.12.1`,
   ContentLib `^1.10.0` y FicsitWiremod `^14.1.65`. Al elegir el archivo, la página muestra el aviso «falta el
   campo SemVersion» aunque lo lea bien (1.0.0); la subida del 7-dic-2026 salió correcta igualmente.

Circuitry no tiene licencia publicada ni texto de permisos. Se publicó sin preguntar a su autor por decisión del
propietario; si el autor pide retirarlo, se retira.

## Si Circuitry cambia

Si una versión nueva de Circuitry añade o renombra recetas, hay que regenerar `circuitry-recipes.txt` desde su
paquete y volver a construir. Los parches de recetas que no existen solo producen un error en el log de ContentLib.
