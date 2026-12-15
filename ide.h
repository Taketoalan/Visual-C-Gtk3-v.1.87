#ifndef IDE_H
#define IDE_H

#include <gtk/gtk.h>
#include <sqlite3.h>
#include <stdbool.h>

#define MAX_CONTROLS 128
#define MAX_FORMS 32

typedef enum {
    CTRL_BUTTON,
    CTRL_TOGGLEBUTTON,
    CTRL_LABEL,
    CTRL_ENTRY,
    CTRL_SEARCHENTRY,
    CTRL_TEXTVIEW,
    CTRL_CHECKBUTTON,
    CTRL_RADIOBUTTON,
    CTRL_COMBOBOX,
    CTRL_COMBOBOX_TEXT,
    CTRL_SPINBUTTON,
    CTRL_PROGRESSBAR,
    CTRL_LEVELBAR,
    CTRL_SCALE,
    CTRL_SWITCH,
    CTRL_IMAGE,
    CTRL_SPINNER,
    CTRL_CALENDAR,
    CTRL_TREEVIEW,
    CTRL_FRAME,
    CTRL_SEPARATOR,
    CTRL_LINKBUTTON,
    CTRL_VOLUMEBUTTON,
    CTRL_COLORBUTTON
} ControlType;

typedef struct {
    int id;
    ControlType type;
    char name[64];
    char text[128];
    char signal_name[64];
    char handler_name[64];
    int x;
    int y;
    int width;
    int height;
    GtkWidget *widget;
} FormControl;

typedef struct {
    char name[64];
    char file_name[128];
    int width;
    int height;
    FormControl controls[MAX_CONTROLS];
    int control_count;
} FormItem;

typedef struct {
    GtkWidget *window;
    GtkWidget *main_paned_h;
    GtkWidget *right_paned_h;
    GtkWidget *center_paned_v;

    /* Explorador de Proyectos */
    GtkTreeStore *project_store;
    GtkWidget *project_tree;

    /* Área Central */
    GtkWidget *notebook;
    GtkWidget *form_canvas;
    GtkWidget *form_frame;
    GtkWidget *code_view;
    GtkTextBuffer *code_buffer;

    /* Inspector de Propiedades */
    GtkWidget *prop_name_entry;
    GtkWidget *prop_text_entry;
    GtkWidget *prop_signal_combo;
    GtkWidget *prop_handler_entry;
    GtkWidget *prop_x_spin;
    GtkWidget *prop_y_spin;
    GtkWidget *prop_w_spin;
    GtkWidget *prop_h_spin;

    /* Consola */
    GtkWidget *console_view;
    GtkTextBuffer *console_buffer;

    /* Estado del Proyecto */
    char project_dir[256];
    char project_name[64];
    char language[8];
    char db_path[256];
    sqlite3 *db;

    /* Formularios del Proyecto */
    FormItem forms[MAX_FORMS];
    int form_count;
    int active_form_idx;

    /* Controles en el Formulario Activo */
    FormControl controls[MAX_CONTROLS];
    int control_count;
    int selected_control_idx;
    bool is_dark_theme;
} IDEState;

extern IDEState ide;

/* Funciones de UI y Consola */
void log_console(const char *msg);
void toggle_theme(GtkWidget *widget, gpointer data);
void show_about_dialog(GtkWidget *widget, gpointer data);
void refresh_project_tree(void);

/* Diseñador de Formularios (designer.c) */
GtkWidget* create_toolbox_panel(void);
GtkWidget* create_form_designer_panel(void);
GtkWidget* create_properties_panel(void);
void update_properties_inspector(int idx);
void generate_c_code_from_form(void);
void delete_selected_control(void);
void init_default_form(void);
void add_new_form_dialog(GtkWidget *widget, gpointer data);
void switch_to_form(int form_idx);

/* Gestor SQLite3 y Reportes (db_manager.c) */
void open_database_designer(GtkWidget *widget, gpointer data);
void open_db_table_designer(GtkWidget *widget, gpointer data);
void open_db_table_data_dialog(const char *table_name);
void generate_sqlite_report(GtkWidget *widget, gpointer data);
void connect_project_db(const char *path);

/* Compilador, Proyectos y Ejecución (compiler.c) */
void compile_and_run_project(GtkWidget *widget, gpointer data);
void create_new_project_dialog(GtkWidget *widget, gpointer data);
void open_project_dialog(GtkWidget *widget, gpointer data);
void highlight_code_error_line(int line_num, const char *detail);
void clear_code_error_highlights(void);
void suggest_fix_for_error(const char *err_line, const char *lang);

#endif