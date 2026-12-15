#include "ide.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TABLE_COLS 32
#define DESIGNER_MAX_COLS 12

typedef struct {
    char col_name[128];
    char col_type[64];
    bool is_pk;
    bool is_autoincrement;
    GtkWidget *entry;
} TableColField;

typedef struct {
    char table_name[128];
    TableColField fields[MAX_TABLE_COLS];
    int field_count;
    GtkListStore *grid_store;
    GtkWidget *grid_view;
    GtkWidget *status_label;
} TableDataContext;

typedef struct {
    GtkWidget *name_entry;
    GtkWidget *path_lbl;
    GtkListStore *store;
    GtkWidget *view;
} DbDlgCtx;

typedef struct {
    GtkWidget *tbl_name_entry;
    GtkWidget *col_entries[DESIGNER_MAX_COLS];
    GtkWidget *type_combos[DESIGNER_MAX_COLS];
    GtkWidget *pk_checks[DESIGNER_MAX_COLS];
    GtkWidget *nn_checks[DESIGNER_MAX_COLS];
    GtkWidget *uq_checks[DESIGNER_MAX_COLS];
    GtkWidget *sql_preview_label;
} TableDesignerCtx;

static void escape_sqlite_ident(const char *src, char *dst, size_t dst_sz) {
    size_t j = 0;
    if (!src || dst_sz == 0) {
        if (dst_sz > 0) dst[0] = '\0';
        return;
    }
    for (size_t i = 0; src[i] != '\0' && j + 1 < dst_sz; i++) {
        if (src[i] == '"') {
            if (j + 2 < dst_sz) {
                dst[j++] = '"';
                dst[j++] = '"';
            } else {
                break;
            }
        } else {
            dst[j++] = src[i];
        }
    }
    dst[j] = '\0';
}

static bool build_create_table_sql(TableDesignerCtx *ctx, GString *out_sql) {
    if (!ctx || !out_sql) return false;

    const char *raw_tname = gtk_entry_get_text(GTK_ENTRY(ctx->tbl_name_entry));
    while (*raw_tname == ' ' || *raw_tname == '\t') raw_tname++;

    if (strlen(raw_tname) == 0) {
        g_string_assign(out_sql, "-- Ingresa un nombre de tabla válido");
        return false;
    }

    char esc_tname[256];
    escape_sqlite_ident(raw_tname, esc_tname, sizeof(esc_tname));

    GString *cols_sql = g_string_new("");
    int valid_cols = 0;
    int pk_count = 0;

    for (int i = 0; i < DESIGNER_MAX_COLS; i++) {
        const char *raw_cname = gtk_entry_get_text(GTK_ENTRY(ctx->col_entries[i]));
        while (*raw_cname == ' ' || *raw_cname == '\t') raw_cname++;

        if (strlen(raw_cname) == 0) continue;

        char esc_cname[256];
        escape_sqlite_ident(raw_cname, esc_cname, sizeof(esc_cname));

        gchar *ctype = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(ctx->type_combos[i]));
        const char *type_str = (ctype && strlen(ctype) > 0) ? ctype : "TEXT";

        bool is_pk = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ctx->pk_checks[i]));
        bool is_nn = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ctx->nn_checks[i]));
        bool is_uq = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ctx->uq_checks[i]));

        if (valid_cols > 0) {
            g_string_append(cols_sql, ", ");
        }

        g_string_append_printf(cols_sql, "\"%s\" %s", esc_cname, type_str);

        if (is_pk) {
            pk_count++;
            if (g_ascii_strcasecmp(type_str, "INTEGER") == 0 && pk_count == 1) {
                g_string_append(cols_sql, " PRIMARY KEY AUTOINCREMENT");
            } else {
                g_string_append(cols_sql, " PRIMARY KEY");
            }
        }
        if (is_nn && !is_pk) {
            g_string_append(cols_sql, " NOT NULL");
        }
        if (is_uq && !is_pk) {
            g_string_append(cols_sql, " UNIQUE");
        }

        if (ctype) g_free(ctype);
        valid_cols++;
    }

    if (valid_cols == 0) {
        g_string_free(cols_sql, TRUE);
        g_string_assign(out_sql, "-- Define al menos una columna para la tabla");
        return false;
    }

    g_string_printf(out_sql, "CREATE TABLE IF NOT EXISTS \"%s\" (%s);", esc_tname, cols_sql->str);
    g_string_free(cols_sql, TRUE);
    return true;
}

static void update_table_designer_preview(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    TableDesignerCtx *ctx = (TableDesignerCtx *)user_data;
    if (!ctx || !ctx->sql_preview_label) return;

    GString *preview = g_string_new("");
    build_create_table_sql(ctx, preview);
    gtk_label_set_text(GTK_LABEL(ctx->sql_preview_label), preview->str);
    g_string_free(preview, TRUE);
}

static void refresh_db_tables_list(GtkListStore *store) {
    if (!store) return;
    gtk_list_store_clear(store);
    if (!ide.db) return;

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(ide.db,
        "SELECT name, sql FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name;",
        -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *tname = (const char *)sqlite3_column_text(stmt, 0);
            const char *tsql = (const char *)sqlite3_column_text(stmt, 1);

            char esc_tname[256];
            escape_sqlite_ident(tname ? tname : "", esc_tname, sizeof(esc_tname));

            char info_sql[512];
            snprintf(info_sql, sizeof(info_sql), "PRAGMA table_info(\"%s\");", esc_tname);
            int col_cnt = 0;
            sqlite3_stmt *c_stmt = NULL;
            if (sqlite3_prepare_v2(ide.db, info_sql, -1, &c_stmt, NULL) == SQLITE_OK) {
                while (sqlite3_step(c_stmt) == SQLITE_ROW) col_cnt++;
                sqlite3_finalize(c_stmt);
            }

            char cols_str[32];
            snprintf(cols_str, sizeof(cols_str), "%d", col_cnt);

            GtkTreeIter iter;
            gtk_list_store_append(store, &iter);
            gtk_list_store_set(store, &iter,
                0, tname ? tname : "",
                1, cols_str,
                2, tsql ? tsql : "",
                -1);
        }
        sqlite3_finalize(stmt);
    }
}

void connect_project_db(const char *path) {
    if (ide.db) {
        sqlite3_close(ide.db);
        ide.db = NULL;
    }
    if (sqlite3_open(path, &ide.db) == SQLITE_OK) {
        log_console("[SQLITE3] Base de datos conectada correctamente.");
    } else {
        log_console("[ERROR] No se pudo abrir la base de datos SQLite3.");
    }
}

static void on_db_create_clicked(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    DbDlgCtx *c = (DbDlgCtx *)user_data;
    if (!c) return;

    const char *raw = gtk_entry_get_text(GTK_ENTRY(c->name_entry));
    if (!raw || strlen(raw) == 0) return;

    char clean[128];
    snprintf(clean, sizeof(clean), "%s", raw);
    char *dot = strstr(clean, ".db");
    if (dot) *dot = '\0';
    if (strlen(clean) == 0) snprintf(clean, sizeof(clean), "nueva_bd");

    snprintf(ide.db_path, sizeof(ide.db_path), "%s/%s.db", ide.project_dir, clean);
    connect_project_db(ide.db_path);
    refresh_project_tree();
    refresh_db_tables_list(c->store);

    char m[400];
    snprintf(m, sizeof(m), "<b>BD Activa:</b> %s", ide.db_path);
    gtk_label_set_markup(GTK_LABEL(c->path_lbl), m);
    log_console("[SQLITE3] Nueva base de datos creada y conectada:");
    log_console(ide.db_path);
}

static void on_db_new_table_clicked(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    DbDlgCtx *c = (DbDlgCtx *)user_data;
    open_db_table_designer(NULL, NULL);
    if (c && c->store) {
        refresh_db_tables_list(c->store);
    }
}

static void on_db_fill_table_clicked(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    DbDlgCtx *c = (DbDlgCtx *)user_data;
    if (!c || !c->view) return;

    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(c->view));
    GtkTreeModel *m = NULL;
    GtkTreeIter it;
    if (gtk_tree_selection_get_selected(sel, &m, &it)) {
        gchar *tname = NULL;
        gtk_tree_model_get(m, &it, 0, &tname, -1);
        if (tname) {
            open_db_table_data_dialog(tname);
            g_free(tname);
        }
    }
}

static void on_db_drop_table_clicked(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    DbDlgCtx *c = (DbDlgCtx *)user_data;
    if (!c || !c->view || !ide.db) return;

    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(c->view));
    GtkTreeModel *m = NULL;
    GtkTreeIter it;
    if (gtk_tree_selection_get_selected(sel, &m, &it)) {
        gchar *tname = NULL;
        gtk_tree_model_get(m, &it, 0, &tname, -1);
        if (tname) {
            char esc_tname[256];
            escape_sqlite_ident(tname, esc_tname, sizeof(esc_tname));

            char sql[512];
            snprintf(sql, sizeof(sql), "DROP TABLE IF EXISTS \"%s\";", esc_tname);
            if (sqlite3_exec(ide.db, sql, NULL, NULL, NULL) == SQLITE_OK) {
                refresh_db_tables_list(c->store);
                refresh_project_tree();
                log_console("[SQLITE3] Tabla eliminada desde diseñador de BD.");
            }
            g_free(tname);
        }
    }
}

void open_database_designer(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;

    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Diseñador de Base de Datos SQLite3",
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "Cerrar", GTK_RESPONSE_CLOSE,
        NULL
    );
    gtk_window_set_default_size(GTK_WINDOW(dialog), 780, 580);
    gtk_window_set_resizable(GTK_WINDOW(dialog), TRUE);

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 10);
    gtk_widget_set_vexpand(vbox, TRUE);
    gtk_widget_set_hexpand(vbox, TRUE);
    gtk_box_pack_start(GTK_BOX(content), vbox, TRUE, TRUE, 0);

    GtkWidget *create_frame = gtk_frame_new("Crear Nueva Base de Datos (.db)");
    GtkWidget *create_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(create_grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(create_grid), 6);
    gtk_container_set_border_width(GTK_CONTAINER(create_grid), 8);

    GtkWidget *db_name_entry = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(db_name_entry), "nueva_bd");
    gtk_widget_set_hexpand(db_name_entry, TRUE);
    GtkWidget *btn_create_db = gtk_button_new_with_label("Crear y Conectar BD");

    gtk_grid_attach(GTK_GRID(create_grid), gtk_label_new("Nombre de BD:"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(create_grid), db_name_entry, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(create_grid), btn_create_db, 2, 0, 1, 1);
    gtk_container_add(GTK_CONTAINER(create_frame), create_grid);
    gtk_box_pack_start(GTK_BOX(vbox), create_frame, FALSE, FALSE, 2);

    GtkWidget *path_lbl = gtk_label_new(NULL);
    char path_msg[400];
    snprintf(path_msg, sizeof(path_msg), "<b>BD Activa:</b> %s", ide.db_path);
    gtk_label_set_markup(GTK_LABEL(path_lbl), path_msg);
    gtk_label_set_line_wrap(GTK_LABEL(path_lbl), TRUE);
    gtk_widget_set_halign(path_lbl, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(vbox), path_lbl, FALSE, FALSE, 2);

    GtkListStore *tables_store = gtk_list_store_new(3, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    GtkWidget *tables_view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(tables_store));

    const char *headers[] = { "Tabla", "Columnas", "Sentencia SQL" };
    for (int c = 0; c < 3; c++) {
        GtkCellRenderer *ren = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(headers[c], ren, "text", c, NULL);
        gtk_tree_view_column_set_resizable(col, TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(tables_view), col);
    }

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 240);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_widget_set_hexpand(scroll, TRUE);
    gtk_container_add(GTK_CONTAINER(scroll), tables_view);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 4);

    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *btn_new_tbl = gtk_button_new_with_label("+ Diseñar Nueva Tabla");
    GtkWidget *btn_fill_tbl = gtk_button_new_with_label("Llenar / Ver Datos");
    GtkWidget *btn_drop_tbl = gtk_button_new_with_label("Eliminar Tabla");
    gtk_box_pack_start(GTK_BOX(btn_box), btn_new_tbl, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(btn_box), btn_fill_tbl, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(btn_box), btn_drop_tbl, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(vbox), btn_box, FALSE, FALSE, 2);

    refresh_db_tables_list(tables_store);

    DbDlgCtx dctx = { db_name_entry, path_lbl, tables_store, tables_view };

    g_signal_connect(btn_create_db, "clicked", G_CALLBACK(on_db_create_clicked), &dctx);
    g_signal_connect(btn_new_tbl, "clicked", G_CALLBACK(on_db_new_table_clicked), &dctx);
    g_signal_connect(btn_fill_tbl, "clicked", G_CALLBACK(on_db_fill_table_clicked), &dctx);
    g_signal_connect(btn_drop_tbl, "clicked", G_CALLBACK(on_db_drop_table_clicked), &dctx);

    gtk_widget_show_all(dialog);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

void open_db_table_designer(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;

    if (!ide.db) {
        connect_project_db(ide.db_path);
        if (!ide.db) {
            log_console("[SQLITE3] No hay conexión activa con la base de datos.");
            return;
        }
    }

    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Diseñador Visual de Tablas SQLite3",
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "Crear Tabla", GTK_RESPONSE_ACCEPT,
        "Cancelar", GTK_RESPONSE_CANCEL,
        NULL
    );
    gtk_window_set_default_size(GTK_WINDOW(dialog), 820, 620);
    gtk_window_set_resizable(GTK_WINDOW(dialog), TRUE);

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget *outer_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(outer_vbox), 10);
    gtk_widget_set_vexpand(outer_vbox, TRUE);
    gtk_widget_set_hexpand(outer_vbox, TRUE);
    gtk_box_pack_start(GTK_BOX(content), outer_vbox, TRUE, TRUE, 0);

    TableDesignerCtx dctx;
    memset(&dctx, 0, sizeof(TableDesignerCtx));

    GtkWidget *top_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(top_grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(top_grid), 6);

    dctx.tbl_name_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(dctx.tbl_name_entry), "Nombre de la tabla (ej. clientes)");
    gtk_widget_set_hexpand(dctx.tbl_name_entry, TRUE);
    gtk_grid_attach(GTK_GRID(top_grid), gtk_label_new("Nombre de Tabla:"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(top_grid), dctx.tbl_name_entry, 1, 0, 1, 1);
    gtk_box_pack_start(GTK_BOX(outer_vbox), top_grid, FALSE, FALSE, 2);

    g_signal_connect(dctx.tbl_name_entry, "changed", G_CALLBACK(update_table_designer_preview), &dctx);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 280);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_widget_set_hexpand(scroll, TRUE);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 5);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 6);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 6);

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Columna"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Tipo SQLite"), 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Clave Primaria"), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Obligatorio"), 3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Único"), 4, 0, 1, 1);

    for (int i = 0; i < DESIGNER_MAX_COLS; i++) {
        dctx.col_entries[i] = gtk_entry_new();
        gtk_entry_set_placeholder_text(GTK_ENTRY(dctx.col_entries[i]), i == 0 ? "id" : "campo_opcional");
        gtk_widget_set_hexpand(dctx.col_entries[i], TRUE);

        dctx.type_combos[i] = gtk_combo_box_text_new();
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(dctx.type_combos[i]), "INTEGER");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(dctx.type_combos[i]), "TEXT");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(dctx.type_combos[i]), "REAL");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(dctx.type_combos[i]), "NUMERIC");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(dctx.type_combos[i]), "BLOB");
        gtk_combo_box_set_active(GTK_COMBO_BOX(dctx.type_combos[i]), i == 0 ? 0 : 1);

        dctx.pk_checks[i] = gtk_check_button_new_with_label("PK / AUTO");
        if (i == 0) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(dctx.pk_checks[i]), TRUE);

        dctx.nn_checks[i] = gtk_check_button_new_with_label("NOT NULL");
        dctx.uq_checks[i] = gtk_check_button_new_with_label("UNIQUE");

        gtk_grid_attach(GTK_GRID(grid), dctx.col_entries[i], 0, i + 1, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), dctx.type_combos[i], 1, i + 1, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), dctx.pk_checks[i], 2, i + 1, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), dctx.nn_checks[i], 3, i + 1, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), dctx.uq_checks[i], 4, i + 1, 1, 1);

        g_signal_connect(dctx.col_entries[i], "changed", G_CALLBACK(update_table_designer_preview), &dctx);
        g_signal_connect(dctx.type_combos[i], "changed", G_CALLBACK(update_table_designer_preview), &dctx);
        g_signal_connect(dctx.pk_checks[i], "toggled", G_CALLBACK(update_table_designer_preview), &dctx);
        g_signal_connect(dctx.nn_checks[i], "toggled", G_CALLBACK(update_table_designer_preview), &dctx);
        g_signal_connect(dctx.uq_checks[i], "toggled", G_CALLBACK(update_table_designer_preview), &dctx);
    }

    gtk_container_add(GTK_CONTAINER(scroll), grid);
    gtk_box_pack_start(GTK_BOX(outer_vbox), scroll, TRUE, TRUE, 4);

    GtkWidget *preview_frame = gtk_frame_new("Vista Previa SQL");
    dctx.sql_preview_label = gtk_label_new("-- Ingresa un nombre de tabla válido");
    gtk_label_set_line_wrap(GTK_LABEL(dctx.sql_preview_label), TRUE);
    gtk_label_set_selectable(GTK_LABEL(dctx.sql_preview_label), TRUE);
    gtk_widget_set_halign(dctx.sql_preview_label, GTK_ALIGN_START);
    gtk_container_set_border_width(GTK_CONTAINER(dctx.sql_preview_label), 6);
    gtk_container_add(GTK_CONTAINER(preview_frame), dctx.sql_preview_label);
    gtk_box_pack_start(GTK_BOX(outer_vbox), preview_frame, FALSE, FALSE, 2);

    gtk_widget_show_all(dialog);

    while (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        GString *sql = g_string_new("");
        if (!build_create_table_sql(&dctx, sql)) {
            log_console("[SQLITE3] Revisa el nombre de la tabla y al menos una columna.");
            g_string_free(sql, TRUE);
            continue;
        }

        char *err = NULL;
        if (sqlite3_exec(ide.db, sql->str, NULL, NULL, &err) == SQLITE_OK) {
            log_console("[SQLITE3] Tabla creada visualmente:");
            log_console(sql->str);
            refresh_project_tree();
            g_string_free(sql, TRUE);
            break;
        } else {
            log_console("[SQLITE3] Error al crear la tabla:");
            if (err) {
                log_console(err);
                sqlite3_free(err);
            }
            g_string_free(sql, TRUE);
        }
    }

    gtk_widget_destroy(dialog);
}

static void reload_table_rows_view(TableDataContext *ctx) {
    if (!ide.db || !ctx || !ctx->grid_store) return;

    gtk_list_store_clear(ctx->grid_store);

    char esc_tname[256];
    escape_sqlite_ident(ctx->table_name, esc_tname, sizeof(esc_tname));

    char sql[512];
    snprintf(sql, sizeof(sql), "SELECT * FROM \"%s\";", esc_tname);

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(ide.db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        log_console("[SQLITE3] Error al consultar registros de la tabla.");
        return;
    }

    int n_cols = sqlite3_column_count(stmt);
    if (n_cols > MAX_TABLE_COLS) n_cols = MAX_TABLE_COLS;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        GtkTreeIter iter;
        gtk_list_store_append(ctx->grid_store, &iter);
        for (int c = 0; c < n_cols; c++) {
            const unsigned char *txt = sqlite3_column_text(stmt, c);
            gtk_list_store_set(ctx->grid_store, &iter, c, txt ? (const char *)txt : "NULL", -1);
        }
    }

    sqlite3_finalize(stmt);
}

static void on_insert_row_clicked(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    TableDataContext *ctx = (TableDataContext *)user_data;
    if (!ide.db || !ctx) return;

    int insert_indices[MAX_TABLE_COLS];
    int insert_count = 0;

    for (int i = 0; i < ctx->field_count; i++) {
        const char *val = gtk_entry_get_text(GTK_ENTRY(ctx->fields[i].entry));
        if (ctx->fields[i].is_pk && (!val || strlen(val) == 0)) {
            continue;
        }
        insert_indices[insert_count++] = i;
    }

    if (insert_count == 0) {
        gtk_label_set_text(GTK_LABEL(ctx->status_label), "Ingresa al menos un valor para insertar.");
        return;
    }

    char esc_tname[256];
    escape_sqlite_ident(ctx->table_name, esc_tname, sizeof(esc_tname));

    GString *sql = g_string_new("");
    g_string_append_printf(sql, "INSERT INTO \"%s\" (", esc_tname);
    for (int k = 0; k < insert_count; k++) {
        char esc_cname[256];
        escape_sqlite_ident(ctx->fields[insert_indices[k]].col_name, esc_cname, sizeof(esc_cname));
        if (k > 0) g_string_append(sql, ", ");
        g_string_append_printf(sql, "\"%s\"", esc_cname);
    }
    g_string_append(sql, ") VALUES (");
    for (int k = 0; k < insert_count; k++) {
        if (k > 0) g_string_append(sql, ", ");
        g_string_append(sql, "?");
    }
    g_string_append(sql, ");");

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(ide.db, sql->str, -1, &stmt, NULL) != SQLITE_OK) {
        log_console("[SQLITE3] Error al preparar INSERT:");
        log_console(sqlite3_errmsg(ide.db));
        gtk_label_set_text(GTK_LABEL(ctx->status_label), sqlite3_errmsg(ide.db));
        g_string_free(sql, TRUE);
        return;
    }

    for (int k = 0; k < insert_count; k++) {
        TableColField *f = &ctx->fields[insert_indices[k]];
        const char *val = gtk_entry_get_text(GTK_ENTRY(f->entry));

        if (!val || strlen(val) == 0) {
            sqlite3_bind_null(stmt, k + 1);
        } else if (g_ascii_strcasecmp(f->col_type, "INTEGER") == 0) {
            sqlite3_bind_int64(stmt, k + 1, g_ascii_strtoll(val, NULL, 10));
        } else if (g_ascii_strcasecmp(f->col_type, "REAL") == 0 || g_ascii_strcasecmp(f->col_type, "NUMERIC") == 0) {
            sqlite3_bind_double(stmt, k + 1, g_ascii_strtod(val, NULL));
        } else {
            sqlite3_bind_text(stmt, k + 1, val, -1, SQLITE_TRANSIENT);
        }
    }

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        sqlite3_finalize(stmt);
        g_string_free(sql, TRUE);

        for (int i = 0; i < ctx->field_count; i++) {
            gtk_entry_set_text(GTK_ENTRY(ctx->fields[i].entry), "");
        }
        reload_table_rows_view(ctx);
        gtk_label_set_text(GTK_LABEL(ctx->status_label), "Registro insertado correctamente.");
        log_console("[SQLITE3] Nuevo registro insertado en tabla:");
        log_console(ctx->table_name);
    } else {
        const char *err = sqlite3_errmsg(ide.db);
        gtk_label_set_text(GTK_LABEL(ctx->status_label), err);
        log_console("[SQLITE3] Error al insertar registro:");
        log_console(err);
        sqlite3_finalize(stmt);
        g_string_free(sql, TRUE);
    }
}

void open_db_table_data_dialog(const char *table_name) {
    if (!ide.db || !table_name || strlen(table_name) == 0) {
        log_console("[SQLITE3] Selecciona una tabla válida para llenar datos.");
        return;
    }

    TableDataContext ctx;
    memset(&ctx, 0, sizeof(TableDataContext));
    snprintf(ctx.table_name, sizeof(ctx.table_name), "%s", table_name);

    char esc_tname[256];
    escape_sqlite_ident(ctx.table_name, esc_tname, sizeof(esc_tname));

    char pragma_sql[512];
    snprintf(pragma_sql, sizeof(pragma_sql), "PRAGMA table_info(\"%s\");", esc_tname);
    sqlite3_stmt *p_stmt = NULL;
    if (sqlite3_prepare_v2(ide.db, pragma_sql, -1, &p_stmt, NULL) != SQLITE_OK) {
        log_console("[SQLITE3] No se pudo leer la estructura de la tabla.");
        return;
    }

    while (sqlite3_step(p_stmt) == SQLITE_ROW && ctx.field_count < MAX_TABLE_COLS) {
        const unsigned char *cname = sqlite3_column_text(p_stmt, 1);
        const unsigned char *ctype = sqlite3_column_text(p_stmt, 2);
        int pk = sqlite3_column_int(p_stmt, 5);

        TableColField *f = &ctx.fields[ctx.field_count++];
        snprintf(f->col_name, sizeof(f->col_name), "%s", cname ? (const char *)cname : "col");
        snprintf(f->col_type, sizeof(f->col_type), "%s", (ctype && strlen((const char *)ctype) > 0) ? (const char *)ctype : "TEXT");
        f->is_pk = (pk > 0);
        f->is_autoincrement = (f->is_pk && g_ascii_strcasecmp(f->col_type, "INTEGER") == 0);
    }
    sqlite3_finalize(p_stmt);

    if (ctx.field_count == 0) {
        log_console("[SQLITE3] La tabla no tiene columnas.");
        return;
    }

    char win_title[200];
    snprintf(win_title, sizeof(win_title), "Llenar Tabla SQLite3: %s", ctx.table_name);

    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        win_title,
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "Cerrar", GTK_RESPONSE_CLOSE,
        NULL
    );
    gtk_window_set_default_size(GTK_WINDOW(dialog), 760, 540);
    gtk_window_set_resizable(GTK_WINDOW(dialog), TRUE);

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget *main_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(main_vbox), 10);
    gtk_widget_set_vexpand(main_vbox, TRUE);
    gtk_widget_set_hexpand(main_vbox, TRUE);
    gtk_box_pack_start(GTK_BOX(content), main_vbox, TRUE, TRUE, 0);

    GtkWidget *form_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(form_grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(form_grid), 8);

    for (int i = 0; i < ctx.field_count; i++) {
        char lbl_buf[200];
        snprintf(lbl_buf, sizeof(lbl_buf), "%s (%s)%s:",
            ctx.fields[i].col_name,
            ctx.fields[i].col_type,
            ctx.fields[i].is_autoincrement ? " [Auto]" : "");

        GtkWidget *lbl = gtk_label_new(lbl_buf);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);

        ctx.fields[i].entry = gtk_entry_new();
        gtk_widget_set_hexpand(ctx.fields[i].entry, TRUE);
        if (ctx.fields[i].is_autoincrement) {
            gtk_entry_set_placeholder_text(GTK_ENTRY(ctx.fields[i].entry), "Automático si se deja vacío");
        } else {
            gtk_entry_set_placeholder_text(GTK_ENTRY(ctx.fields[i].entry), ctx.fields[i].col_type);
        }

        gtk_grid_attach(GTK_GRID(form_grid), lbl, 0, i, 1, 1);
        gtk_grid_attach(GTK_GRID(form_grid), ctx.fields[i].entry, 1, i, 1, 1);
    }

    GtkWidget *btn_insert = gtk_button_new_with_label("Insertar Registro");
    g_signal_connect(btn_insert, "clicked", G_CALLBACK(on_insert_row_clicked), &ctx);
    gtk_grid_attach(GTK_GRID(form_grid), btn_insert, 1, ctx.field_count, 1, 1);

    gtk_box_pack_start(GTK_BOX(main_vbox), form_grid, FALSE, FALSE, 4);

    GType col_types[MAX_TABLE_COLS];
    for (int i = 0; i < ctx.field_count; i++) {
        col_types[i] = G_TYPE_STRING;
    }
    ctx.grid_store = gtk_list_store_newv(ctx.field_count, col_types);
    ctx.grid_view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(ctx.grid_store));

    for (int i = 0; i < ctx.field_count; i++) {
        GtkCellRenderer *ren = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(
            ctx.fields[i].col_name, ren, "text", i, NULL);
        gtk_tree_view_column_set_resizable(col, TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(ctx.grid_view), col);
    }

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 180);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_widget_set_hexpand(scroll, TRUE);
    gtk_container_add(GTK_CONTAINER(scroll), ctx.grid_view);
    gtk_box_pack_start(GTK_BOX(main_vbox), scroll, TRUE, TRUE, 4);

    ctx.status_label = gtk_label_new("Listo para insertar registros.");
    gtk_widget_set_halign(ctx.status_label, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(main_vbox), ctx.status_label, FALSE, FALSE, 2);

    reload_table_rows_view(&ctx);
    gtk_widget_show_all(dialog);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

void generate_sqlite_report(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    if (!ide.db) return;

    char report_path[512];
    snprintf(report_path, sizeof(report_path), "%s/Reporte_General.html", ide.project_dir);
    FILE *f = fopen(report_path, "w");
    if (!f) return;

    fprintf(f, "<!DOCTYPE html><html><head><meta charset='UTF-8'>"
               "<title>Reporte SQLite3 - Visual C GTK3</title>"
               "<style>body{font-family:sans-serif;margin:20px;}table{border-collapse:collapse;width:100%%;margin-bottom:20px;}"
               "th,td{border:1px solid #888;padding:8px;text-align:left;}th{background:#2c3e50;color:white;}</style></head><body>"
               "<h1>Reporte de Base de Datos: %s</h1>", ide.project_name);

    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(ide.db,
        "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%';",
        -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *tname = (const char*)sqlite3_column_text(stmt, 0);
            fprintf(f, "<h2>Tabla: %s</h2><table><tr>", tname);

            char esc_tname[256];
            escape_sqlite_ident(tname ? tname : "", esc_tname, sizeof(esc_tname));

            char q[512];
            snprintf(q, sizeof(q), "SELECT * FROM \"%s\";", esc_tname);
            sqlite3_stmt *rows;
            if (sqlite3_prepare_v2(ide.db, q, -1, &rows, NULL) == SQLITE_OK) {
                int cols = sqlite3_column_count(rows);
                for (int c = 0; c < cols; c++) {
                    fprintf(f, "<th>%s</th>", sqlite3_column_name(rows, c));
                }
                fprintf(f, "</tr>");
                while (sqlite3_step(rows) == SQLITE_ROW) {
                    fprintf(f, "<tr>");
                    for (int c = 0; c < cols; c++) {
                        const char *val = (const char*)sqlite3_column_text(rows, c);
                        fprintf(f, "<td>%s</td>", val ? val : "NULL");
                    }
                    fprintf(f, "</tr>");
                }
                sqlite3_finalize(rows);
            }
            fprintf(f, "</table>");
        }
        sqlite3_finalize(stmt);
    }

    fprintf(f, "</body></html>");
    fclose(f);

    log_console("[REPORTE] Reporte generado en:");
    log_console(report_path);

    char cmd[600];
    snprintf(cmd, sizeof(cmd), "xdg-open \"%s\" &", report_path);
    int res = system(cmd);
    (void)res;
}