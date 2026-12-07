# Compilar el plugin en GitHub Actions (sin el PC del propietario)

Añadido el 7-dic-2026. El workflow `.github/workflows/mod-build.yml` compila y empaqueta un plugin de `mod/`
(por defecto `SlgSpike`) para **Win64** (cliente) y **Linux** (servidor dedicado) en un runner gratuito de GitHub.
Es una adaptación del CI oficial de SML v3.12.1 (`satisfactorymodding/SatisfactoryModLoader`,
`.github/workflows/build.yml`), que corre en una máquina propia de 64 GB. Aquí se libera disco, se añade swap y
se baja el paralelismo a 4 acciones.

**Estado: preparado, no ejecutado.** Todavía no se ha lanzado ninguna vez porque faltan los secretos. Nada de lo
de abajo está comprobado en un runner real.

## Lo que tiene que hacer el propietario (una vez)

Son credenciales personales: solo las puede crear el titular de las cuentas.

1. **Cuenta de Audiokinetic** (gratuita) en <https://www.audiokinetic.com/>. Wwise es obligatorio para el
   proyecto de inicio aunque el mod no tenga sonido (documentación de SML, «Dependencies»).
2. **Token del motor**: un PAT clásico de GitHub con el scope `repo`, de la cuenta que tiene acceso a
   `satisfactorymodding/UnrealEngine` (<https://github.com/settings/tokens/new>). El `GITHUB_TOKEN` del workflow
   no puede leer ese repositorio privado.
3. En este repo, *Settings → Secrets and variables → Actions → New repository secret*:

   | Secreto | Valor |
   | --- | --- |
   | `UE_TOKEN` | el PAT del paso 2 |
   | `WWISE_EMAIL` | el correo de la cuenta de Audiokinetic |
   | `WWISE_PASSWORD` | su contraseña |

4. Fusiona en `main` el PR que añade este workflow: GitHub solo ofrece *Run workflow* para un
   `workflow_dispatch` cuyo archivo está en la rama por defecto.
5. *Actions → Mod build (Unreal) → Run workflow*. Al terminar, el zip del plugin queda como artefacto.

## Riesgos conocidos

- **Disco**: la documentación de SML dice que los archivos del motor «exceden drásticamente» los límites de los
  runners gratuitos (14 GB garantizados). El motor son 8,8 GB comprimidos; el tamaño descomprimido no está medido.
  El workflow borra herramientas preinstaladas y usa `/mnt`; si aun así no cabe, la alternativa es un runner
  propio (por ejemplo, el PC del propietario) o un runner de pago.
- **Tiempo**: en la máquina de SML tarda unos 26 min. En 4 CPU la estimación (no medida) es de 2 a 3,5 h, dentro
  del límite de 6 h por trabajo.
- **Cabeceras**: la auditoría de símbolos del spike se hizo contra CL 502094 / SML 3.12.0. El workflow compila
  contra SML v3.12.1 (CL ≥ 520140), que es lo que corre ahora el servidor (CL 523335). Si algo cambió, la primera
  ejecución lo dirá con el error del compilador.
- **Licencias**: el motor, MSVC y Wwise no se pueden publicar. El workflow no cachea nada y solo sube el zip del
  plugin.
