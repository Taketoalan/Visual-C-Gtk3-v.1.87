#include "ide.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAX_VISUAL_COLS 24

typedef struct {
    char name[64];
    char type[24];
    bool pk;
    bool not_null;
    bool auto_inc;
} VisualColumn;

typedef struct {
    GtkWidget *ent_table_name;
    GtkWidget *cols_list_box;
    GtkWidget *ent_col_name;
    GtkWidget *cmb_col_type;
    GtkWidget *chk_pk;
    GtkWidget *chk_nn;
    GtkWidget *chk_ai;
    VisualColumn cols[MAX_VISUAL_COLS];
    int col_count;
} TableDesignerUI;

typedef struct {
    char table_name[128];
    int col_count;
    char col_names[MAX_VISUAL_COLS][64];
    GtkWidget *input_entries[MAX_VISUAL_COLS];
    GtkWidget *tree_view;
    GtkListStore *list_store;
} TableDataUI;

static bool is_valid_sql_ident(const char *s) {
    if (!s || !s[0]) return false;
    if (!(g_ascii_isalpha(s[0]) || s[0] == '_')) return false;
    for (size_t i = 1; s[i] != '\0'; i++) {
        if (!(g_ascii_isalnum(s[i]) || s[i] == '_')) return false;
    }
    return true;
}

static void sync_tables_to_project_tree(void) {
    if (!ide.db) return;

    int kept = 0;
    for (int i = 0; i < ide.item_count; i++) {
        if (ide.items[i].kind != PROJ_ITEM_TABLE) {
            ide.items[kept++] = ide.items[i];
        }
    }
    ide.item_count = kept;

    sqlite3_stmt *stmt = NULL;
    const char *sql = "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name;";
    if (sqlite3_prepare_v2(ide.db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *tname = (const char *)sqlite3_column_text(stmt, 0);
            if (tname) {
                register_project_element(PROJ_ITEM_TABLE, tname, ide.db_path);
            }
        }
        sqlite3_finalize(stmt);
    }
    refresh_project_tree();
}

void connect_project_db(const char *path) {
    if (!path || !*path) return;

    if (ide.db) {
        sqlite3_close(ide.db);
        ide.db = NULL;
    }

    snprintf(ide.db_path, sizeof(ide.db_path), "%s", path);
    if (sqlite3_open(ide.db_path, &ide.db) != SQLITE_OK) {
        char err[512];
        snprintf(err, sizeof(err), "[SQLITE3] Error al abrir %s: %s",
                 ide.db_path, ide.db ? sqlite3_errmsg(ide.db) : "sin memoria");
        log_console(err);
        if (ide.db) {
            sqlite3_close(ide.db);
            ide.db = NULL;
        }
        return;
    }

    gchar *base = g_path_get_basename(ide.db_path);
    register_project_element(PROJ_ITEM_DB, base, ide.db_path);
    g_free(base);

    sync_tables_to_project_tree();
    char msg[560];
    snprintf(msg, sizeof(msg), "[SQLITE3] Base de datos conectada: %s", ide.db_path);
    log_console(msg);
}

void open_database_designer(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Creador Visual de Base de Datos SQLite3",
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "_Crear / Conectar", GTK_RESPONSE_OK,
        "_Abrir Existente...", 101,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        NULL
    );
    gtk_window_set_default_size(GTK_WINDOW(dlg), 480, 210);

    GtkWidget *box = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);

    char cur_info[560];
    snprintf(cur_info, sizeof(cur_info), "BD actual: %s",
             ide.db_path[0] ? ide.db_path : "(ninguna)");
    GtkWidget *lbl_cur = gtk_label_new(cur_info);
    gtk_widget_set_halign(lbl_cur, GTK_ALIGN_START);

    GtkWidget *lbl_name = gtk_label_new("Nombre de la base de datos (.db):");
    gtk_widget_set_halign(lbl_name, GTK_ALIGN_START);

    GtkWidget *ent_db = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(ent_db), "datos.db");

    const char *target_folder = ide.project_dir[0] ? ide.project_dir : "Visual-C-GTK3_Proyectos";
    char folder_hint[320];
    snprintf(folder_hint, sizeof(folder_hint), "Carpeta destino: %s/", target_folder);
    GtkWidget *lbl_dir = gtk_label_new(folder_hint);
    gtk_widget_set_halign(lbl_dir, GTK_ALIGN_START);

    gtk_box_pack_start(GTK_BOX(box), lbl_cur, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(box), lbl_name, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(box), ent_db, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(box), lbl_dir, FALSE, FALSE, 4);
    gtk_widget_show_all(dlg);

    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    if (resp == GTK_RESPONSE_OK) {
        const char *dbname = gtk_entry_get_text(GTK_ENTRY(ent_db));
        if (dbname && *dbname) {
            char clean_name[256];
            snprintf(clean_name, sizeof(clean_name), "%s", dbname);
            if (!g_str_has_suffix(clean_name, ".db")) {
                size_t len = strlen(clean_name);
                if (len + 3 < sizeof(clean_name)) {
                    strcat(clean_name, ".db");
                }
            }

            if (g_path_is_absolute(clean_name)) {
                connect_project_db(clean_name);
            } else {
                const char *root_dir = ide.project_dir[0] ? ide.project_dir : "Visual-C-GTK3_Proyectos";
                if (!ide.project_dir[0]) {
                    mkdir(root_dir, 0755);
                }
                char full_path[560];
                snprintf(full_path, sizeof(full_path), "%s/%s", root_dir, clean_name);
                connect_project_db(full_path);
            }
        }
    } else if (resp == 101) {
        gtk_widget_destroy(dlg);
        GtkWidget *chooser = gtk_file_chooser_dialog_new(
            "Seleccionar Base de Datos SQLite3",
            GTK_WINDOW(ide.window),
            GTK_FILE_CHOOSER_ACTION_OPEN,
            "_Cancelar", GTK_RESPONSE_CANCEL,
            "_Abrir", GTK_RESPONSE_ACCEPT,
            NULL
        );
        if (gtk_dialog_run(GTK_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
            char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
            if (fn) {
                connect_project_db(fn);
                g_free(fn);
            }
        }
        gtk_widget_destroy(chooser);
        return;
    }

    gtk_widget_destroy(dlg);
}

static void refresh_visual_columns_list(TableDesignerUI *ui) {
    if (!ui || !ui->cols_list_box) return;

    GList *children = gtk_container_get_children(GTK_CONTAINER(ui->cols_list_box));
    for (GList *l = children; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    for (int i = 0; i < ui->col_count; i++) {
        VisualColumn *c = &ui->cols[i];
        char desc[256];
        snprintf(desc, sizeof(desc), "%d. %s  [%s]%s%s%s",
                 i + 1,
                 c->name,
                 c->type,
                 c->pk ? "  PK" : "",
                 c->auto_inc ? "  AUTO" : "",
                 c->not_null ? "  NOT NULL" : "");

        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *lbl = gtk_label_new(desc);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 2);
        gtk_box_pack_start(GTK_BOX(ui->cols_list_box), row, FALSE, FALSE, 2);
    }

    gtk_widget_show_all(ui->cols_list_box);
}

static void on_add_visual_column_clicked(GtkWidget *btn, gpointer user_data) {
    (void)btn;
    TableDesignerUI *ui = (TableDesignerUI *)user_data;
    if (!ui || ui->col_count >= MAX_VISUAL_COLS) return;

    const char *cname = gtk_entry_get_text(GTK_ENTRY(ui->ent_col_name));
    gchar *ctype = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(ui->cmb_col_type));
    bool pk = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ui->chk_pk));
    bool nn = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ui->chk_nn));
    bool ai = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ui->chk_ai));

    if (!is_valid_sql_ident(cname)) {
        log_console("[DISEÑADOR TABLAS] Nombre de columna inválido (usa letras, números y '_').");
        if (ctype) g_free(ctype);
        return;
    }

    VisualColumn *c = &ui->cols[ui->col_count++];
    memset(c, 0, sizeof(*c));
    snprintf(c->name, sizeof(c->name), "%s", cname);
    snprintf(c->type, sizeof(c->type), "%s", ctype ? ctype : "TEXT");
    c->pk = pk;
    c->not_null = nn;
    c->auto_inc = (ai && pk && strcmp(c->type, "INTEGER") == 0);

    if (ctype) g_free(ctype);

    gtk_entry_set_text(GTK_ENTRY(ui->ent_col_name), "");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->chk_pk), FALSE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->chk_nn), FALSE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->chk_ai), FALSE);

    refresh_visual_columns_list(ui);
}

static void on_remove_last_visual_column_clicked(GtkWidget *btn, gpointer user_data) {
    (void)btn;
    TableDesignerUI *ui = (TableDesignerUI *)user_data;
    if (!ui || ui->col_count <= 0) return;
    ui->col_count--;
    refresh_visual_columns_list(ui);
}

void open_db_table_designer(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    if (!ide.db) {
        connect_project_db("Visual-C-GTK3_Proyectos/datos.db");
    }
    if (!ide.db) return;

    TableDesignerUI ui;
    memset(&ui, 0, sizeof(ui));

    snprintf(ui.cols[0].name, sizeof(ui.cols[0].name), "id");
    snprintf(ui.cols[0].type, sizeof(ui.cols[0].type), "INTEGER");
    ui.cols[0].pk = true;
    ui.cols[0].auto_inc = true;

    snprintf(ui.cols[1].name, sizeof(ui.cols[1].name), "nombre");
    snprintf(ui.cols[1].type, sizeof(ui.cols[1].type), "TEXT");
    ui.cols[1].not_null = true;

    ui.col_count = 2;

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Diseñador Visual de Tablas",
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "_Crear Tabla", GTK_RESPONSE_OK,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        NULL
    );
    gtk_window_set_default_size(GTK_WINDOW(dlg), 560, 440);

    GtkWidget *box = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);

    ui.ent_table_name = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui.ent_table_name), "Nombre de la tabla (ej. personas)");
    gtk_box_pack_start(GTK_BOX(box), gtk_label_new("Nombre de la tabla:"), FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(box), ui.ent_table_name, FALSE, FALSE, 4);

    GtkWidget *add_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(add_grid), 6);
    gtk_grid_set_row_spacing(GTK_GRID(add_grid), 6);

    ui.ent_col_name = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui.ent_col_name), "Columna (ej. edad)");
    gtk_widget_set_hexpand(ui.ent_col_name, TRUE);

    ui.cmb_col_type = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui.cmb_col_type), "TEXT");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui.cmb_col_type), "INTEGER");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui.cmb_col_type), "REAL");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui.cmb_col_type), "BLOB");
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui.cmb_col_type), 0);

    ui.chk_pk = gtk_check_button_new_with_label("PK");
    ui.chk_nn = gtk_check_button_new_with_label("NOT NULL");
    ui.chk_ai = gtk_check_button_new_with_label("AUTO");

    GtkWidget *btn_add_col = gtk_button_new_with_label("+ Columna");
    GtkWidget *btn_del_col = gtk_button_new_with_label("- Última");

    gtk_grid_attach(GTK_GRID(add_grid), ui.ent_col_name, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(add_grid), ui.cmb_col_type, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(add_grid), ui.chk_pk, 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(add_grid), ui.chk_nn, 3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(add_grid), ui.chk_ai, 4, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(add_grid), btn_add_col, 5, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(add_grid), btn_del_col, 6, 0, 1, 1);

    g_signal_connect(btn_add_col, "clicked", G_CALLBACK(on_add_visual_column_clicked), &ui);
    g_signal_connect(btn_del_col, "clicked", G_CALLBACK(on_remove_last_visual_column_clicked), &ui);

    gtk_box_pack_start(GTK_BOX(box), add_grid, FALSE, FALSE, 6);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    ui.cols_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_container_add(GTK_CONTAINER(sc), ui.cols_list_box);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 4);

    refresh_visual_columns_list(&ui);
    gtk_widget_show_all(dlg);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        const char *tname = gtk_entry_get_text(GTK_ENTRY(ui.ent_table_name));
        if (!is_valid_sql_ident(tname)) {
            log_console("[DISEÑADOR TABLAS] Nombre de tabla inválido.");
        } else if (ui.col_count <= 0) {
            log_console("[DISEÑADOR TABLAS] Agrega al menos una columna.");
        } else {
            GString *sql = g_string_new("");
            g_string_append_printf(sql, "CREATE TABLE IF NOT EXISTS %s (", tname);

            for (int i = 0; i < ui.col_count; i++) {
                VisualColumn *c = &ui.cols[i];
                g_string_append_printf(sql, "%s %s", c->name, c->type);
                if (c->pk) {
                    g_string_append(sql, " PRIMARY KEY");
                    if (c->auto_inc) {
                        g_string_append(sql, " AUTOINCREMENT");
                    }
                }
                if (c->not_null && !c->pk) {
                    g_string_append(sql, " NOT NULL");
                }
                if (i + 1 < ui.col_count) {
                    g_string_append(sql, ", ");
                }
            }
            g_string_append(sql, ");");

            char *errmsg = NULL;
            if (sqlite3_exec(ide.db, sql->str, NULL, NULL, &errmsg) == SQLITE_OK) {
                char msg[256];
                snprintf(msg, sizeof(msg), "[SQLITE3] Tabla '%s' creada visualmente.", tname);
                log_console(msg);
                sync_tables_to_project_tree();
            } else {
                char err[512];
                snprintf(err, sizeof(err), "[SQLITE3 ERROR] %s", errmsg ? errmsg : "error");
                log_console(err);
                if (errmsg) sqlite3_free(errmsg);
            }
            g_string_free(sql, TRUE);
        }
    }

    gtk_widget_destroy(dlg);
}

static void reload_table_data_grid(TableDataUI *ui) {
    if (!ui || !ui->list_store || !ide.db) return;
    gtk_list_store_clear(ui->list_store);

    char sql[512];
    snprintf(sql, sizeof(sql), "SELECT rowid, * FROM %s LIMIT 200;", ui->table_name);
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(ide.db, sql, -1, &stmt, NULL) != SQLITE_OK) return;

    int total_cols = sqlite3_column_count(stmt);
    int data_cols = (total_cols > 1) ? (total_cols - 1) : 0;
    if (data_cols > MAX_VISUAL_COLS) data_cols = MAX_VISUAL_COLS;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        GtkTreeIter iter;
        gtk_list_store_append(ui->list_store, &iter);

        long long rowid = sqlite3_column_int64(stmt, 0);
        char rbuf[32];
        snprintf(rbuf, sizeof(rbuf), "%lld", rowid);
        gtk_list_store_set(ui->list_store, &iter, 0, rbuf, -1);

        for (int c = 0; c < data_cols; c++) {
            const char *txt = (const char *)sqlite3_column_text(stmt, c + 1);
            gtk_list_store_set(ui->list_store, &iter, c + 1, txt ? txt : "", -1);
        }
    }

    sqlite3_finalize(stmt);
}

static void on_insert_visual_row_clicked(GtkWidget *btn, gpointer user_data) {
    (void)btn;
    TableDataUI *ui = (TableDataUI *)user_data;
    if (!ui || !ide.db || ui->col_count <= 0) return;

    int active_cols[MAX_VISUAL_COLS];
    int active_count = 0;

    for (int i = 0; i < ui->col_count; i++) {
        const char *val = gtk_entry_get_text(GTK_ENTRY(ui->input_entries[i]));
        if (val && val[0] != '\0') {
            active_cols[active_count++] = i;
        }
    }

    GString *sql = g_string_new("");
    if (active_count == 0) {
        g_string_append_printf(sql, "INSERT INTO %s DEFAULT VALUES;", ui->table_name);
    } else {
        g_string_append_printf(sql, "INSERT INTO %s (", ui->table_name);
        for (int k = 0; k < active_count; k++) {
            g_string_append(sql, ui->col_names[active_cols[k]]);
            if (k + 1 < active_count) g_string_append(sql, ", ");
        }
        g_string_append(sql, ") VALUES (");
        for (int k = 0; k < active_count; k++) {
            const char *val = gtk_entry_get_text(GTK_ENTRY(ui->input_entries[active_cols[k]]));
            char *esc = sqlite3_mprintf("%Q", val);
            g_string_append(sql, esc ? esc : "NULL");
            if (esc) sqlite3_free(esc);
            if (k + 1 < active_count) g_string_append(sql, ", ");
        }
        g_string_append(sql, ");");
    }

    char *errmsg = NULL;
    if (sqlite3_exec(ide.db, sql->str, NULL, NULL, &errmsg) == SQLITE_OK) {
        for (int i = 0; i < ui->col_count; i++) {
            gtk_entry_set_text(GTK_ENTRY(ui->input_entries[i]), "");
        }
        reload_table_data_grid(ui);
        log_console("[DATOS] Registro insertado correctamente.");
    } else {
        char err[512];
        snprintf(err, sizeof(err), "[SQLITE3 INSERT ERROR] %s", errmsg ? errmsg : "error");
        log_console(err);
        if (errmsg) sqlite3_free(errmsg);
    }

    g_string_free(sql, TRUE);
}

static void on_delete_visual_row_clicked(GtkWidget *btn, gpointer user_data) {
    (void)btn;
    TableDataUI *ui = (TableDataUI *)user_data;
    if (!ui || !ide.db || !ui->tree_view) return;

    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(ui->tree_view));
    GtkTreeModel *model;
    GtkTreeIter iter;
    if (!gtk_tree_selection_get_selected(sel, &model, &iter)) {
        log_console("[DATOS] Selecciona una fila para eliminar.");
        return;
    }

    gchar *rowid_str = NULL;
    gtk_tree_model_get(model, &iter, 0, &rowid_str, -1);
    if (!rowid_str) return;

    char sql[256];
    snprintf(sql, sizeof(sql), "DELETE FROM %s WHERE rowid = %lld;",
             ui->table_name, atoll(rowid_str));
    g_free(rowid_str);

    char *errmsg = NULL;
    if (sqlite3_exec(ide.db, sql, NULL, NULL, &errmsg) == SQLITE_OK) {
        reload_table_data_grid(ui);
        log_console("[DATOS] Registro eliminado.");
    } else {
        char err[512];
        snprintf(err, sizeof(err), "[SQLITE3 DELETE ERROR] %s", errmsg ? errmsg : "error");
        log_console(err);
        if (errmsg) sqlite3_free(errmsg);
    }
}

void open_db_table_data_dialog(const char *table_name) {
    if (!ide.db || !is_valid_sql_ident(table_name)) return;

    TableDataUI ui;
    memset(&ui, 0, sizeof(ui));
    snprintf(ui.table_name, sizeof(ui.table_name), "%s", table_name);

    char pragma_sql[256];
    snprintf(pragma_sql, sizeof(pragma_sql), "PRAGMA table_info(%s);", table_name);
    sqlite3_stmt *pstmt = NULL;
    if (sqlite3_prepare_v2(ide.db, pragma_sql, -1, &pstmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(pstmt) == SQLITE_ROW && ui.col_count < MAX_VISUAL_COLS) {
            const char *cname = (const char *)sqlite3_column_text(pstmt, 1);
            if (cname) {
                snprintf(ui.col_names[ui.col_count++], sizeof(ui.col_names[0]), "%s", cname);
            }
        }
        sqlite3_finalize(pstmt);
    }

    if (ui.col_count <= 0) return;

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        table_name,
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "_Cerrar", GTK_RESPONSE_CLOSE,
        NULL
    );
    gtk_window_set_default_size(GTK_WINDOW(dlg), 720, 480);

    GtkWidget *box = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);

    GtkWidget *form_frame = gtk_frame_new("Ingresar Nuevo Registro");
    GtkWidget *form_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(form_grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(form_grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(form_grid), 8);
    gtk_container_add(GTK_CONTAINER(form_frame), form_grid);

    for (int i = 0; i < ui.col_count; i++) {
        GtkWidget *lbl = gtk_label_new(ui.col_names[i]);
        gtk_widget_set_halign(lbl, GTK_ALIGN_END);
        ui.input_entries[i] = gtk_entry_new();
        gtk_entry_set_placeholder_text(GTK_ENTRY(ui.input_entries[i]), ui.col_names[i]);
        gtk_widget_set_hexpand(ui.input_entries[i], TRUE);

        int row = i / 2;
        int col_base = (i % 2) * 2;
        gtk_grid_attach(GTK_GRID(form_grid), lbl, col_base, row, 1, 1);
        gtk_grid_attach(GTK_GRID(form_grid), ui.input_entries[i], col_base + 1, row, 1, 1);
    }

    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *btn_insert = gtk_button_new_with_label("Insertar Registro");
    GtkWidget *btn_delete = gtk_button_new_with_label("Eliminar Seleccionado");
    g_signal_connect(btn_insert, "clicked", G_CALLBACK(on_insert_visual_row_clicked), &ui);
    g_signal_connect(btn_delete, "clicked", G_CALLBACK(on_delete_visual_row_clicked), &ui);
    gtk_box_pack_start(GTK_BOX(btn_box), btn_insert, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(btn_box), btn_delete, FALSE, FALSE, 0);

    int last_row = (ui.col_count + 1) / 2;
    gtk_grid_attach(GTK_GRID(form_grid), btn_box, 0, last_row, 4, 1);
    gtk_box_pack_start(GTK_BOX(box), form_frame, FALSE, FALSE, 6);

    GType store_types[MAX_VISUAL_COLS + 1];
    for (int i = 0; i <= ui.col_count; i++) {
        store_types[i] = G_TYPE_STRING;
    }
    ui.list_store = gtk_list_store_newv(ui.col_count + 1, store_types);
    ui.tree_view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(ui.list_store));

    GtkCellRenderer *r_rowid = gtk_cell_renderer_text_new();
    GtkTreeViewColumn *c_rowid = gtk_tree_view_column_new_with_attributes("rowid", r_rowid, "text", 0, NULL);
    gtk_tree_view_append_column(GTK_TREE_VIEW(ui.tree_view), c_rowid);

    for (int i = 0; i < ui.col_count; i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(
            ui.col_names[i], r, "text", i + 1, NULL);
        gtk_tree_view_column_set_resizable(col, TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(ui.tree_view), col);
    }

    reload_table_data_grid(&ui);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(sc), ui.tree_view);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 4);

    gtk_widget_show_all(dlg);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

void generate_sqlite_report(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    if (!ide.db) return;

    const char *out_path = "reporte_bd.html";
    FILE *fp = fopen(out_path, "w");
    if (!fp) {
        log_console("[REPORTE] No se pudo crear reporte_bd.html");
        return;
    }

    fprintf(fp, "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>Reporte SQLite3</title></head><body>");
    fprintf(fp, "<h1>Reporte de Base de Datos: %s</h1>", ide.db_path);

    sqlite3_stmt *stmt = NULL;
    const char *q_tbl = "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name;";
    if (sqlite3_prepare_v2(ide.db, q_tbl, -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *tname = (const char *)sqlite3_column_text(stmt, 0);
            fprintf(fp, "<h2>Tabla: %s</h2><table border=\"1\" cellpadding=\"4\"><tr>", tname);

            char q_rows[256];
            snprintf(q_rows, sizeof(q_rows), "SELECT * FROM %s;", tname);
            sqlite3_stmt *rstmt = NULL;
            if (sqlite3_prepare_v2(ide.db, q_rows, -1, &rstmt, NULL) == SQLITE_OK) {
                int cols = sqlite3_column_count(rstmt);
                for (int i = 0; i < cols; i++) {
                    fprintf(fp, "<th>%s</th>", sqlite3_column_name(rstmt, i));
                }
                fprintf(fp, "</tr>");
                while (sqlite3_step(rstmt) == SQLITE_ROW) {
                    fprintf(fp, "<tr>");
                    for (int i = 0; i < cols; i++) {
                        const char *v = (const char *)sqlite3_column_text(rstmt, i);
                        fprintf(fp, "<td>%s</td>", v ? v : "");
                    }
                    fprintf(fp, "</tr>");
                }
                sqlite3_finalize(rstmt);
            }
            fprintf(fp, "</table>");
        }
        sqlite3_finalize(stmt);
    }

    fprintf(fp, "</body></html>");
    fclose(fp);

    register_project_element(PROJ_ITEM_REPORT, "reporte_bd.html", out_path);
    refresh_project_tree();
    log_console("[REPORTE] Reporte generado en reporte_bd.html");
}