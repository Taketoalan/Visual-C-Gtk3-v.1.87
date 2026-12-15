# Visual-C-Gtk3 v.1.87

![icon](icon/icono.png)

IDE visual escrito en **C** con interfaz **GTK+ 3** para crear aplicaciones en **C y C++**,
diseñar formularios, manipular controles GTK3, trabajar con **SQLite**, generar reportes
y mostrar una consola integrada.

**Desarrollado por:** Alan Rodriguez O. (taketoalan@gmail.com)
**Créditos:** @OpenCode-Big-Pickle, @Gemini ai

---

## Compilación y ejecución

Requisitos (verificados en el equipo):

- `gtk+-3.0` (3.24.x)
- `gtksourceview-3.0`
- `vte-2.91`
- `sqlite3`
- `gcc` / `g++` y `make`

```bash
cd ~/Visual-C-Gtk3
make
./Visual-C-Gtk3
```

Si se pasa un proyecto guardado como argumento, se abre directamente:

```bash
./Visual-C-Gtk3 ~Visual-C-GTK3/proyecto_actual/
```

---

## Características principales

### Ventana principal
- Título: **Visual-C-Gtk3 v.1.87**.
- Tamaño inicial calculado a partir de la pantalla (92% x 90%).
- Botones y menú para **maximizar**, **minimizar**, **restaurar**, **pantalla completa**
  (F11) y **ajustar a la pantalla**.
- Cierre desde el botón de la ventana o *Archivo → Salir* (Ctrl+Q).
- Temas **oscuro** y **claro** en *Ver*.

## Tema Claro
![img](img/vcgtk_claro.png)


## Tema Oscuro
![img](img/vcgtk_oscuro.png)


### Diseñador de formularios
- Paleta con 24 controles GTK3 organizados por categorías:
  básicos, entradas, contenedores, datos y ventanas.
- Los controles se ven dentro del formulario (estilo Gambas3) y se **mueven con el mouse**
  (arrastre con captura global del puntero).
- Inspector de propiedades: tipo, nombre (ID válido en C), texto/etiqueta, tooltip,
  posición X/Y, ancho/alto, visibilidad y habilitación.
- Eliminar (tecla *Supr*) y duplicar control.
- Varios formularios, con pestañas propias de diseño; se pueden crear, renombrar y borrar.
- Generación de código C o C++ a partir del diseño, incluyendo tablas `GtkTreeView`,
  combos, contenedores y señales básicas.

### Ventana Principal y Diseñador de Formularios

![img](img/grapics_form.png)

## Proyecto en Ejecucion

![img](img/form.png)

### Consola
- Terminal VTE real (`bash`) en una franja de ~215 px a todo el ancho, en la parte
  inferior: la ventana completa cabe en pantalla y no se corta la consola.
  Al convertirla en ventana flotante, la franja se oculta automáticamente.
- La paleta de controles muestra un icono del tema GTK junto a cada control y el
  nombre completo (un control por fila, sin recortes; se ajusta con salto de línea).
- Comandos enviados desde el campo de entrada, limpieza de pantalla y salida de
  mensajes del IDE.
- Se puede convertir en ventana flotante desde *Ver / Ventanas → Ventana de consola*.

### Proyectos
- Panel izquierdo (Proyecto) y derecho (propiedades y controles) con ancho fijo de ~290 px, redimensionable
  arrastrando el separador; se puede restaurar desde *Diseño → Restaurar tamaño de los paneles*.
- Explorador de archivos con Formularios, Código fuente, Base de datos y Reportes.
- Crear, eliminar, renombrar y abrir formularios con doble clic.
- Guardar en `Proyecto_GTK3_bin` (GKeyFile), abrir con Ctrl+O y guardar como.
- carpeta por defecto: `~/Visual-C-GTK3/proyecto_actual/`.

### SQLite
- Crear/abrir base de datos.
- **Diseñador de tablas**: columnas editables, tipo SQLite, PK, NOT NULL, valor por
  defecto, reordenar columnas y vista previa SQL editable.
- **Explorador / SQL**: lista de tablas, ver datos, eliminar tabla y ejecutar
  `SELECT`, `INSERT`, `CREATE`, `PRAGMA`, etc.; resultados en una tabla.
- Exportar esquema a `schema.sql`.

### Diseñador Visual de Tablas

![img](img/tabla_create.png)

### Ingreso de Datos de la Tabla

![img](img/create_campo.png)

### Reportes
- Reporte HTML abrible en el navegador.

### Reporte en Navegador Web

![img](img/Reporte.png)

### Acerca de
`Ayuda → Acerca de Visual-C-Gtk3 v.1.87` muestra:

> Visual-C-Gtk3 v.1.87
> Desarrollado por Alan Rodriguez O.(taketoalan@gmail.com) y @OpenCode-Big-Pickle,@Gemini ai


## Estructura

```
Visual-C-Gtk3
.
├── Makefile                  # Reglas de compilación con gcc y pkg-config (gtk+-3.0, sqlite3)
├── ide.h                     # Estructuras globales (IDEState, FormControl, FormItem), enums y prototipos
├── main.c                    # Ventana principal, menús, barra de herramientas, GtkPaned y explorador
├── designer.c                # Paleta de 24 controles GTK3, lienzo, propiedades, señales/eventos y generador C
├── db_manager.c              # Gestión SQLite3, diseñador de tablas, inserción de datos y reportes HTML
├── compiler.c                # Gestión de proyectos C/C++, compilación y diagnóstico de errores en código
└── proyecto_actual/          # Directorio de trabajo predeterminado (creado en tiempo de ejecución)
    ├── datos.db              # Base de datos SQLite3 activa por defecto
    ├── main.c                # Código fuente generado o cargado al compilar
    ├── visual-c-gtk3_bin     # Binario compilado del proyecto (si se compila)
    └── Reporte_General.html  # Reporte HTML generado desde la base de datos (si se exporta)
```

## Archivos y Carpetas Clave

Makefile: Compila main.c, designer.c, db_manager.c y compiler.c en el ejecutable visual-c-gtk3 con -Wall -Wextra -O2.

ide.h: Define ControlType (24 controles), FormControl, FormItem, IDEState (ide) y las funciones compartidas entre módulos.

main.c: Inicializa GTK, construye la interfaz adaptable con GtkPaned, el árbol de proyecto (GtkTreeStore), el cuaderno de pestañas (GtkNotebook) y la consola.

designer.c: Administra los 24 controles en el lienzo (GtkFixed), movimiento y redimensionado, catálogo de señales y eventos GTK3/GDK, inspector de propiedades y generación de código C.

db_manager.c: Conecta bases de datos .db, abre los diálogos de diseño de base de datos, diseño visual de tablas con vista previa SQL, carga de registros y exportación a Reporte_General.html.

compiler.c: Crea o abre proyectos, guarda main.c o main.cpp, ejecuta el compilador (gcc o g++), resalta líneas con errores/advertencias y sugiere correcciones en la consola.

proyecto_actual/: Carpeta generada automáticamente al iniciar el IDE para almacenar la base de datos, código fuente, binario y reportes del proyecto activo.
