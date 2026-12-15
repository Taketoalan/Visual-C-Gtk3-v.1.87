#include "ide.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

IDEState ide;

void log_console(const char *msg) {
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(ide.console_buffer, &end);
    gtk_text_buffer_insert(ide.console_buffer, &end, msg, -1);
    gtk_text_buffer_insert(ide.console_buffer, &end, "\n", -1);
}

void toggle_theme(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    ide.is_dark_theme = !ide.is_dark_theme;
    GtkSettings *settings = gtk_settings_get_default();
    g_object_set(settings, "gtk-application-prefer-dark-theme", ide.is_dark_theme, NULL);
    log_console(ide.is_dark_theme ? "[TEMA] Tema oscuro activado." : "[TEMA] Tema claro activado.");
}

void show_about_dialog(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    GtkWidget *dialog = gtk_about_dialog_new();
    gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(ide.window));
    gtk_about_dialog_set_program_name(GTK_ABOUT_DIALOG(dialog), "Visual-C-GTK3");
    gtk_about_dialog_set_version(GTK_ABOUT_DIALOG(dialog), "v.1.09");
    gtk_about_dialog_set_comments(GTK_ABOUT_DIALOG(dialog),
        "Visual-C-GTK3 v.1.09 Desarrollado por Alan Rodriguez O\n"
        "(taketoalan@gmail.com) y @OpenCode-Big-Pickle,@Gemini ai");
    gtk_about_dialog_set_website(GTK_ABOUT_DIALOG(dialog), "mailto:taketoalan@gmail.com");
    gtk_about_dialog_set_website_label(GTK_ABOUT_DIALOG(dialog), "taketoalan@gmail.com");

    const char *authors[] = {
        "Alan Rodriguez O (taketoalan@gmail.com)",
        "@OpenCode-Big-Pickle",
        "@Gemini ai",
        NULL
    };
    gtk_about_dialog_set_authors(GTK_ABOUT_DIALOG(dialog), authors);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

void refresh_project_tree(void) {
    gtk_tree_store_clear(ide.project_store);
    GtkTreeIter root, forms_iter, db_iter, tables_iter, reports_iter;

    gtk_tree_store_append(ide.project_store, &root, NULL);
    gtk_tree_store_set(ide.project_store, &root, 0, "document-open", 1, ide.project_name, -1);

    /* Formularios */
    gtk_tree_store_append(ide.project_store, &forms_iter, &root);
    gtk_tree_store_set(ide.project_store, &forms_iter, 0, "folder", 1, "Formularios", -1);
    for (int i = 0; i < ide.form_count; i++) {
        GtkTreeIter f_item;
        gtk_tree_store_append(ide.project_store, &f_item, &forms_iter);
        gtk_tree_store_set(ide.project_store, &f_item, 0, "window-new", 1, ide.forms[i].file_name, -1);
    }

    /* Base de Datos SQLite3 */
    const char *db_base = strrchr(ide.db_path, '/');
    char db_label[192];
    snprintf(db_label, sizeof(db_label), "Base de Datos (%s)",
        (db_base && *(db_base + 1) != '\0') ? (db_base + 1) : "SQLite3");

    gtk_tree_store_append(ide.project_store, &db_iter, &root);
    gtk_tree_store_set(ide.project_store, &db_iter, 0, "drive-harddisk", 1, db_label, -1);

    gtk_tree_store_append(ide.project_store, &tables_iter, &db_iter);
    gtk_tree_store_set(ide.project_store, &tables_iter, 0, "view-grid", 1, "Tablas", -1);

    if (ide.db) {
        sqlite3_stmt *stmt;
        if (sqlite3_prepare_v2(ide.db,
            "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%';",
            -1, &stmt, NULL) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const char *tname = (const char*)sqlite3_column_text(stmt, 0);
                GtkTreeIter t_item;
                gtk_tree_store_append(ide.project_store, &t_item, &tables_iter);
                gtk_tree_store_set(ide.project_store, &t_item, 0, "x-office-spreadsheet", 1, tname, -1);
            }
            sqlite3_finalize(stmt);
        }
    }

    /* Reportes */
    gtk_tree_store_append(ide.project_store, &reports_iter, &root);
    gtk_tree_store_set(ide.project_store, &reports_iter, 0, "document-print", 1, "Reportes", -1);
    GtkTreeIter r1;
    gtk_tree_store_append(ide.project_store, &r1, &reports_iter);
    gtk_tree_store_set(ide.project_store, &r1, 0, "text-x-generic", 1, "Reporte_General.html", -1);

    gtk_tree_view_expand_all(GTK_TREE_VIEW(ide.project_tree));
}

static bool is_existing_sqlite_table(const char *name) {
    if (!ide.db || !name) return false;
    bool found = false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(ide.db,
        "SELECT name FROM sqlite_master WHERE type='table' AND name = ?1 AND name NOT LIKE 'sqlite_%';",
        -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, name, -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            found = true;
        }
        sqlite3_finalize(stmt);
    }
    return found;
}

static void on_project_row_activated(GtkTreeView *tree_view, GtkTreePath *path, GtkTreeViewColumn *column, gpointer data) {
    (void)column; (void)data;
    GtkTreeModel *model = gtk_tree_view_get_model(tree_view);
    GtkTreeIter iter;
    if (gtk_tree_model_get_iter(model, &iter, path)) {
        gchar *label = NULL;
        gtk_tree_model_get(model, &iter, 1, &label, -1);
        if (label) {
            bool opened_form = false;
            for (int i = 0; i < ide.form_count; i++) {
                if (strcmp(label, ide.forms[i].file_name) == 0) {
                    switch_to_form(i);
                    opened_form = true;
                    break;
                }
            }
            if (!opened_form && g_str_has_prefix(label, "Base de Datos")) {
                open_database_designer(NULL, NULL);
            } else if (!opened_form && strcmp(label, "Tablas") == 0) {
                open_db_table_designer(NULL, NULL);
            } else if (!opened_form && is_existing_sqlite_table(label)) {
                open_db_table_data_dialog(label);
            }
            g_free(label);
        }
    }
}

static void on_add_project_item(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Agregar al Proyecto",
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "Formulario", 1,
        "Base de Datos", 2,
        "Tabla SQLite3", 3,
        "Cancelar", GTK_RESPONSE_CANCEL,
        NULL
    );
    gint resp = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);

    if (resp == 1) {
        add_new_form_dialog(NULL, NULL);
    } else if (resp == 2) {
        open_database_designer(NULL, NULL);
    } else if (resp == 3) {
        open_db_table_designer(NULL, NULL);
    }
}

static void on_delete_project_item(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(ide.project_tree));
    GtkTreeModel *model;
    GtkTreeIter iter;
    if (gtk_tree_selection_get_selected(sel, &model, &iter)) {
        gchar *name;
        gtk_tree_model_get(model, &iter, 1, &name, -1);
        if (ide.db &&
            strcmp(name, "Tablas") != 0 &&
            strcmp(name, "Formularios") != 0 &&
            strcmp(name, "Reportes") != 0 &&
            !g_str_has_prefix(name, "Base de Datos") &&
            strcmp(name, ide.project_name) != 0) {
            char sql[256];
            snprintf(sql, sizeof(sql), "DROP TABLE IF EXISTS \"%s\";", name);
            if (sqlite3_exec(ide.db, sql, NULL, NULL, NULL) == SQLITE_OK) {
                log_console("[PROYECTO] Elemento/Tabla eliminado.");
                refresh_project_tree();
            }
        }
        g_free(name);
    }
}

static GtkWidget* create_menu_bar(void) {
    GtkWidget *menubar = gtk_menu_bar_new();

    /* Menú Proyecto */
    GtkWidget *file_menu = gtk_menu_new();
    GtkWidget *file_mi = gtk_menu_item_new_with_label("Proyecto");
    GtkWidget *new_proj_mi = gtk_menu_item_new_with_label("Nuevo Proyecto (C / C++)");
    GtkWidget *open_proj_mi = gtk_menu_item_new_with_label("Abrir proyecto");
    GtkWidget *add_form_mi = gtk_menu_item_new_with_label("Agregar formulario");
    GtkWidget *quit_mi = gtk_menu_item_new_with_label("Salir");
    g_signal_connect(new_proj_mi, "activate", G_CALLBACK(create_new_project_dialog), NULL);
    g_signal_connect(open_proj_mi, "activate", G_CALLBACK(open_project_dialog), NULL);
    g_signal_connect(add_form_mi, "activate", G_CALLBACK(add_new_form_dialog), NULL);
    g_signal_connect(quit_mi, "activate", G_CALLBACK(gtk_main_quit), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(file_menu), new_proj_mi);
    gtk_menu_shell_append(GTK_MENU_SHELL(file_menu), open_proj_mi);
    gtk_menu_shell_append(GTK_MENU_SHELL(file_menu), add_form_mi);
    gtk_menu_shell_append(GTK_MENU_SHELL(file_menu), quit_mi);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(file_mi), file_menu);

    /* Menú Base de Datos y Reportes */
    GtkWidget *db_menu = gtk_menu_new();
    GtkWidget *db_mi = gtk_menu_item_new_with_label("Base de Datos SQLite3");
    GtkWidget *db_des_mi = gtk_menu_item_new_with_label("Diseñador de Base de Datos");
    GtkWidget *tbl_des_mi = gtk_menu_item_new_with_label("Diseñador Visual de Tablas");
    GtkWidget *rep_gen_mi = gtk_menu_item_new_with_label("Generar Reporte Visual");
    g_signal_connect(db_des_mi, "activate", G_CALLBACK(open_database_designer), NULL);
    g_signal_connect(tbl_des_mi, "activate", G_CALLBACK(open_db_table_designer), NULL);
    g_signal_connect(rep_gen_mi, "activate", G_CALLBACK(generate_sqlite_report), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(db_menu), db_des_mi);
    gtk_menu_shell_append(GTK_MENU_SHELL(db_menu), tbl_des_mi);
    gtk_menu_shell_append(GTK_MENU_SHELL(db_menu), rep_gen_mi);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(db_mi), db_menu);

    /* Menú Ejecutar */
    GtkWidget *run_menu = gtk_menu_new();
    GtkWidget *run_mi = gtk_menu_item_new_with_label("Compilar y Ejecutar");
    GtkWidget *build_mi = gtk_menu_item_new_with_label("Generar Código y Compilar (F5)");
    g_signal_connect(build_mi, "activate", G_CALLBACK(compile_and_run_project), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(run_menu), build_mi);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(run_mi), run_menu);

    /* Menú Ver (Temas) */
    GtkWidget *view_menu = gtk_menu_new();
    GtkWidget *view_mi = gtk_menu_item_new_with_label("Ver");
    GtkWidget *theme_mi = gtk_menu_item_new_with_label("Alternar Tema Oscuro / Claro");
    g_signal_connect(theme_mi, "activate", G_CALLBACK(toggle_theme), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(view_menu), theme_mi);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(view_mi), view_menu);

    /* Menú Ayuda / Acerca de */
    GtkWidget *help_menu = gtk_menu_new();
    GtkWidget *help_mi = gtk_menu_item_new_with_label("Ayuda");
    GtkWidget *about_mi = gtk_menu_item_new_with_label("Acerca de");
    g_signal_connect(about_mi, "activate", G_CALLBACK(show_about_dialog), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(help_menu), about_mi);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(help_mi), help_menu);

    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), file_mi);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), db_mi);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), run_mi);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), view_mi);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), help_mi);

    return menubar;
}

static GtkWidget* create_project_explorer(void) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *lbl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(lbl), "<b>Explorador de Proyecto</b>");
    gtk_box_pack_start(GTK_BOX(vbox), lbl, FALSE, FALSE, 4);

    /* Botones Agregar / Eliminar elementos */
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *btn_add = gtk_button_new_with_label("+ Agregar");
    GtkWidget *btn_del = gtk_button_new_with_label("- Eliminar");
    g_signal_connect(btn_add, "clicked", G_CALLBACK(on_add_project_item), NULL);
    g_signal_connect(btn_del, "clicked", G_CALLBACK(on_delete_project_item), NULL);
    gtk_box_pack_start(GTK_BOX(hbox), btn_add, TRUE, TRUE, 2);
    gtk_box_pack_start(GTK_BOX(hbox), btn_del, TRUE, TRUE, 2);
    gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 2);

    ide.project_store = gtk_tree_store_new(2, G_TYPE_STRING, G_TYPE_STRING);
    ide.project_tree = gtk_tree_view_new_with_model(GTK_TREE_MODEL(ide.project_store));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(ide.project_tree), FALSE);
    g_signal_connect(ide.project_tree, "row-activated", G_CALLBACK(on_project_row_activated), NULL);

    GtkTreeViewColumn *col = gtk_tree_view_column_new();
    GtkCellRenderer *icon_ren = gtk_cell_renderer_pixbuf_new();
    GtkCellRenderer *text_ren = gtk_cell_renderer_text_new();
    gtk_tree_view_column_pack_start(col, icon_ren, FALSE);
    gtk_tree_view_column_pack_start(col, text_ren, TRUE);
    gtk_tree_view_column_add_attribute(col, icon_ren, "icon-name", 0);
    gtk_tree_view_column_add_attribute(col, text_ren, "text", 1);
    gtk_tree_view_append_column(GTK_TREE_VIEW(ide.project_tree), col);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), ide.project_tree);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);

    return vbox;
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    memset(&ide, 0, sizeof(IDEState));
    ide.selected_control_idx = -1;
    strcpy(ide.project_name, "Proyecto_GTK3");
    strcpy(ide.language, "C");
    strcpy(ide.project_dir, "./proyecto_actual");
    mkdir(ide.project_dir, 0755);
    snprintf(ide.db_path, sizeof(ide.db_path), "%s/datos.db", ide.project_dir);

    /* Ventana Principal Adaptable */
    ide.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(ide.window), "Visual C GTK3 v1.87");
    gtk_window_set_default_size(GTK_WINDOW(ide.window), 1280, 800);
    gtk_window_set_resizable(GTK_WINDOW(ide.window), TRUE);
    g_signal_connect(ide.window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *root_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(ide.window), root_vbox);

    /* Barra de Menú */
    gtk_box_pack_start(GTK_BOX(root_vbox), create_menu_bar(), FALSE, FALSE, 0);

    /* Barra de Herramientas Rápida */
    GtkWidget *toolbar = gtk_toolbar_new();
    GtkToolItem *tb_run = gtk_tool_button_new(gtk_image_new_from_icon_name("media-playback-start", GTK_ICON_SIZE_SMALL_TOOLBAR), "Ejecutar");
    GtkToolItem *tb_db = gtk_tool_button_new(gtk_image_new_from_icon_name("drive-harddisk", GTK_ICON_SIZE_SMALL_TOOLBAR), "Base de Datos");
    GtkToolItem *tb_tbl = gtk_tool_button_new(gtk_image_new_from_icon_name("view-grid", GTK_ICON_SIZE_SMALL_TOOLBAR), "Diseñar Tabla");
    GtkToolItem *tb_rep = gtk_tool_button_new(gtk_image_new_from_icon_name("document-print", GTK_ICON_SIZE_SMALL_TOOLBAR), "Reportes");
    GtkToolItem *tb_theme = gtk_tool_button_new(gtk_image_new_from_icon_name("weather-clear-night", GTK_ICON_SIZE_SMALL_TOOLBAR), "Tema");
    g_signal_connect(tb_run, "clicked", G_CALLBACK(compile_and_run_project), NULL);
    g_signal_connect(tb_db, "clicked", G_CALLBACK(open_database_designer), NULL);
    g_signal_connect(tb_tbl, "clicked", G_CALLBACK(open_db_table_designer), NULL);
    g_signal_connect(tb_rep, "clicked", G_CALLBACK(generate_sqlite_report), NULL);
    g_signal_connect(tb_theme, "clicked", G_CALLBACK(toggle_theme), NULL);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_run, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_db, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_tbl, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_rep, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_theme, -1);
    gtk_box_pack_start(GTK_BOX(root_vbox), toolbar, FALSE, FALSE, 0);

    /* Contenedores Adaptables (GtkPaned) Estilo Gambas3 */
    ide.main_paned_h = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    ide.right_paned_h = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    ide.center_paned_v = gtk_paned_new(GTK_ORIENTATION_VERTICAL);

    gtk_box_pack_start(GTK_BOX(root_vbox), ide.main_paned_h, TRUE, TRUE, 0);

    /* Panel Izquierdo: Explorador de Proyectos */
    GtkWidget *proj_panel = create_project_explorer();
    gtk_widget_set_size_request(proj_panel, 220, -1);
    gtk_paned_pack1(GTK_PANED(ide.main_paned_h), proj_panel, FALSE, TRUE);
    gtk_paned_pack2(GTK_PANED(ide.main_paned_h), ide.right_paned_h, TRUE, TRUE);

    /* Panel Central: Notebook (Diseñador Visual + Editor de Código) y Consola Inferior */
    ide.notebook = gtk_notebook_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(ide.notebook), create_form_designer_panel(), gtk_label_new("Diseñador de Formulario"));

    ide.code_view = gtk_text_view_new();
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(ide.code_view), TRUE);
    ide.code_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(ide.code_view));
    GtkWidget *code_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(code_scroll), ide.code_view);
    gtk_notebook_append_page(GTK_NOTEBOOK(ide.notebook), code_scroll, gtk_label_new("Código Fuente (C / C++)"));

    /* Consola */
    GtkWidget *console_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *con_lbl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(con_lbl), "<b>Consola de Salida y Compilación</b>");
    gtk_box_pack_start(GTK_BOX(console_box), con_lbl, FALSE, FALSE, 2);

    ide.console_view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(ide.console_view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(ide.console_view), TRUE);
    ide.console_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(ide.console_view));
    GtkWidget *con_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(con_scroll), ide.console_view);
    gtk_box_pack_start(GTK_BOX(console_box), con_scroll, TRUE, TRUE, 0);
    gtk_widget_set_size_request(console_box, -1, 150);

    gtk_paned_pack1(GTK_PANED(ide.center_paned_v), ide.notebook, TRUE, TRUE);
    gtk_paned_pack2(GTK_PANED(ide.center_paned_v), console_box, FALSE, TRUE);

    /* Panel Derecho: Inspector de Propiedades + Paleta de Controles GTK3 con Iconos */
    GtkWidget *right_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_size_request(right_box, 300, -1);
    gtk_box_pack_start(GTK_BOX(right_box), create_properties_panel(), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(right_box), create_toolbox_panel(), TRUE, TRUE, 4);

    gtk_paned_pack1(GTK_PANED(ide.right_paned_h), ide.center_paned_v, TRUE, TRUE);
    gtk_paned_pack2(GTK_PANED(ide.right_paned_h), right_box, FALSE, TRUE);

    init_default_form();
    connect_project_db(ide.db_path);
    refresh_project_tree();
    generate_c_code_from_form();
    log_console("Visual C GTK3 v1.87 listo.");

    gtk_widget_show_all(ide.window);
    gtk_main();

    if (ide.db) sqlite3_close(ide.db);
    return 0;
}