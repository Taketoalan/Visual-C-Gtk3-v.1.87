#ifndef IDE_H
#define IDE_H

#include <gtk/gtk.h>
#include <sqlite3.h>
#include <stdbool.h>

#define MAX_CONTROLS 128
#define MAX_PROJECT_ITEMS 256
#define MAX_UNDO_STATES 64

typedef enum {
    CTRL_LABEL = 0,
    CTRL_BUTTON,
    CTRL_TOGGLEBUTTON,
    CTRL_CHECKBOX,
    CTRL_RADIOBUTTON,
    CTRL_LINKBUTTON,
    CTRL_SWITCH,
    CTRL_ENTRY,
    CTRL_SEARCHENTRY,
    CTRL_SPINBUTTON,
    CTRL_SCALE,
    CTRL_COMBOBOX,
    CTRL_COLORBUTTON,
    CTRL_FONTBUTTON,
    CTRL_FILECHOOSER,
    CTRL_CALENDAR,
    CTRL_TEXTVIEW,
    CTRL_TREEVIEW,
    CTRL_IMAGE,
    CTRL_PROGRESSBAR,
    CTRL_SPINNER,
    CTRL_STATUSBAR,
    CTRL_INFOBAR,
    CTRL_FRAME,
    CTRL_BOX,
    CTRL_GRID,
    CTRL_NOTEBOOK,
    CTRL_SCROLLEDWINDOW,
    CTRL_EXPANDER,
    CTRL_HSEPARATOR,
    CTRL_VSEPARATOR
} ControlType;

typedef enum {
    PROJ_ITEM_FORM = 0,
    PROJ_ITEM_C_FILE,
    PROJ_ITEM_CPP_FILE,
    PROJ_ITEM_DB,
    PROJ_ITEM_TABLE,
    PROJ_ITEM_REPORT,
    PROJ_ITEM_OTHER
} ProjectItemType;

typedef struct {
    ControlType type;
    char name[64];
    char text[128];
    char signal_name[64];
    char callback_name[64];
    int x;
    int y;
    int width;
    int height;
} FormControl;

typedef struct {
    ProjectItemType kind;
    char name[128];
    char path[512];
} ProjectElement;

typedef struct {
    GtkWidget *window;
    GtkWidget *project_tree;
    GtkTreeStore *project_store;
    GtkWidget *palette_box;
    GtkWidget *canvas_area;
    GtkWidget *notebook;
    GtkWidget *code_view;
    GtkTextBuffer *code_buffer;
    GtkWidget *console_view;
    GtkTextBuffer *console_buffer;
    GtkWidget *prop_grid;

    FormControl controls[MAX_CONTROLS];
    int control_count;
    int selected_control_idx;
    bool dragging;
    int drag_offset_x;
    int drag_offset_y;

    ProjectElement items[MAX_PROJECT_ITEMS];
    int item_count;

    char project_name[128];
    char project_dir[256];
    char current_source_path[512];
    char language[16];
    char db_path[512];
    sqlite3 *db;

    char *undo_stack[MAX_UNDO_STATES];
    int undo_count;
    int undo_pos;
    bool applying_history;
    bool dark_theme;
} IDEState;

extern IDEState ide;

/* main.c */
void log_console(const char *msg);
void push_code_undo_snapshot(void);
void undo_code_action(void);
void redo_code_action(void);
void register_project_element(ProjectItemType kind, const char *name, const char *path);
void refresh_project_tree(void);
void add_project_item_dialog(GtkWidget *widget, gpointer data);
void remove_selected_project_item(GtkWidget *widget, gpointer data);
void apply_ide_theme(bool dark);
void on_toggle_theme_clicked(GtkWidget *widget, gpointer data);
void show_about_dialog(GtkWidget *widget, gpointer data);
void highlight_source_syntax_geany(void);
void on_code_buffer_changed_syntax(GtkTextBuffer *buffer, gpointer user_data);
void clear_code_error_highlights(void);
void highlight_code_error_line(int line_num, const char *detail);
void suggest_fix_for_error(const char *err_line, const char *lang);
void save_as_source_dialog(GtkWidget *widget, gpointer data);
void create_new_project_dialog(GtkWidget *widget, gpointer data);
void open_project_dialog(GtkWidget *widget, gpointer data);
void compile_and_run_project(GtkWidget *widget, gpointer data);
void populate_gtk3_palette(void);

/* designer.c */
GdkPixbuf *create_control_icon_pixbuf(ControlType type, int size);
const char *control_type_label(ControlType type);
void init_default_form(void);
void add_control_to_form(ControlType type, int x, int y, const char *custom_text);
void rebuild_properties_panel(void);
void generate_c_code_from_form(void);
gboolean draw_form_canvas(GtkWidget *widget, cairo_t *cr, gpointer data);
gboolean on_canvas_button_press(GtkWidget *widget, GdkEventButton *event, gpointer data);
gboolean on_canvas_motion_notify(GtkWidget *widget, GdkEventMotion *event, gpointer data);
gboolean on_canvas_button_release(GtkWidget *widget, GdkEventButton *event, gpointer data);

/* db_designer.c */
void connect_project_db(const char *path);
void open_database_designer(GtkWidget *widget, gpointer data);
void open_db_table_designer(GtkWidget *widget, gpointer data);
void open_db_table_data_dialog(const char *table_name);
void generate_sqlite_report(GtkWidget *widget, gpointer data);

#endif