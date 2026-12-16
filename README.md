# CanSat KRONOS · TORREX SPACE

Portal técnico del IES Gonzalo Torrente Ballester, Santa Marta de Tormes (Salamanca). Continúa el trabajo de CanSat AURORA con un laboratorio reproducible y documentación de la misión Lázaro.

## En este repositorio

- `index.html`: portal adaptable a móvil. Se abre localmente y no necesita compilarse.
- 24 archivos `.ino` en la raíz y seis ZIP por módulo. Usa los ZIP para conservar las carpetas y los archivos auxiliares.
- Los paquetes ZIP por módulo conservan el código auxiliar y la atribución.
- `librerias.md`: instalación, dependencias y diagnóstico.
- `inventario.json`: cada programa, su fuente y los encabezados que importa.
- Kit FreeCAD v14 y documentación mecánica en la raíz.

## Abrir y publicar

Para revisar la versión local, descomprime el paquete y abre `index.html`. También se puede servir con `python3 -m http.server 8000` desde la carpeta raíz.

Para publicar con GitHub Pages: importa el contenido del ZIP en la raíz de un repositorio nuevo; en **Settings → Pages**, elige **Deploy from a branch**, `main` y `/(root)`. Conserva `.nojekyll` y todas las subcarpetas. Revisa primero la audiencia del sitio en el plan de GitHub que uses y la autorización para compartir cualquier recurso añadible. No es necesario tocar el repositorio de AURORA.

## Estado

- Originales de aula con enlace de procedencia. No se declara compilación, nueva prueba en placa ni validación para vuelo.
- Pendientes de incorporar cuando exista una versión revisada: firmware de vuelo, KiCad/Gerbers de la PCB final, audios de Lázaro, software de estación y datos de vuelo.
- Las librerías de terceros conservan sus propias licencias. No se presupone una nueva licencia para todos los materiales de TORREX SPACE.
- El PDR interno, los datos personales del equipo y el historial de conversaciones no forman parte del portal.

[Documentación oficial de GitHub Pages](https://docs.github.com/en/pages/getting-started-with-github-pages/configuring-a-publishing-source-for-your-github-pages-site). En esta edición también se incluye el ensamblaje conceptual de aviónica en STEP; no es la PCB de producción.
