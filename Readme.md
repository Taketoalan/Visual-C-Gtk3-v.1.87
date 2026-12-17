# Visual-C-GTK3 v2.10

Entorno de desarrollo visual ligero en **C** y **GTK3** con soporte **SQLite3** para diseñar formularios GTK3, editar código fuente con resaltado de sintaxis, gestionar proyectos y administrar bases de datos locales en Linux.

## Novedades de la versión 2.10

- **Pestañas en Diseñador Visual (`GtkNotebook`):** El panel central superior integra dos pestañas:
  - **Diseñador Visual:** Lienzo interactivo con cuadrícula, selección, arrastre y generación de código C/GTK3.
  - **Código:** Editor de código fuente (`GtkTextView`) con resaltado de sintaxis, historial de deshacer/rehacer y marcado de líneas con error al compilar.
- **Organización de paneles:**
  - **Izquierda:** Explorador de Proyecto (árbol de elementos) y Paleta de Controles GTK3 agrupada por categorías con íconos generados vía Cairo.
  - **Centro:** `GtkNotebook` (**Diseñador Visual** / **Código**) arriba y **Consola** de salida/compilación abajo.
  - **Derecha:** Panel de **Propiedades y Señales** para editar nombre, texto, geometría (`X`, `Y`, `Ancho`, `Alto`), señal y callback del control seleccionado.
- **Carpeta centralizada para nuevos proyectos:** Al crear un nuevo proyecto, se crea y utiliza automáticamente `Visual-C-GTK3_Proyectos/<nombre_del_proyecto>/`, incluyendo su base de datos `datos.db`.

## Estructura del proyecto

```text
.
├── Makefile
├── ide.h
├── main.c
├── designer.c
├── db_designer.c
└── README.md
```
## Requisitos y dependencias

En sistemas basados en Debian/Ubuntu:

## Bash
sudo apt update
sudo apt install build-essential pkg-config libgtk-3-dev libsqlite3-dev

## Compilación y ejecución

make clean && make && ./visual_c_gtk3

## Uso básico

## Crear un proyecto: 
  
Ve a Archivo → Nuevo proyecto (o haz clic en Nuevo en la barra de herramientas). 

El proyecto se creará en Visual-C-GTK3_Proyectos/<nombre_del_proyecto>/.

## Diseñar la interfaz: 

Haz clic en un control desde Controles GTK3, arrástralo sobre el lienzo 

en Diseñador Visual y ajusta sus propiedades o señales en Propiedades y Señales.

## Generar y editar código: 

Usa Construir → Generar código desde formulario (o el botón Generar) 

para actualizar y enfocar la pestaña Código.

## Compilar y ejecutar: 

Usa Construir → Compilar y ejecutar (o Ejecutar). Los mensajes de gcc/g++ 

aparecen en la Consola y los errores señalan la línea afectada en el editor.

## Base de datos y reportes: 

Desde el menú Base de Datos puedes ejecutar sentencias SQLite3, crear 

tablas y exportar un reporte en HTML (reporte_bd.html).
