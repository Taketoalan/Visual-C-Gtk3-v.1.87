#include "ide.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

IDEState ide;

static GtkTextTag *tag_keyword = NULL;
static GtkTextTag *tag_string = NULL;
static GtkTextTag *tag_comment = NULL;
static GtkTextTag *tag_error = NULL;
static GtkWidget *combo_lang = NULL;
static GtkWidget *designer_notebook = NULL;

void log_console(const char *msg) {
    if (!ide.console_buffer || !msg) return;
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(ide.console_buffer, &end);
    gtk_text_buffer_insert(ide.console_buffer, &end, msg, -1);
    gtk_text_buffer_insert(ide.console_buffer, &end, "\n", -1);

    if (ide.console_view) {
        GtkTextMark *mark = gtk_text_buffer_get_insert(ide.console_buffer);
        gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(ide.console_view), mark);
    }
}

void push_code_undo_snapshot(void) {
    if (!ide.code_buffer || ide.applying_history) return;

    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(ide.code_buffer, &start, &end);
    gchar *current = gtk_text_buffer_get_text(ide.code_buffer, &start, &end, FALSE);
    if (!current) return;

    if (ide.undo_pos >= 0 && ide.undo_pos < ide.undo_count &&
        ide.undo_stack[ide.undo_pos] &&
        strcmp(ide.undo_stack[ide.undo_pos], current) == 0) {
        g_free(current);
        return;
    }

    for (int i = ide.undo_pos + 1; i < ide.undo_count; i++) {
        g_free(ide.undo_stack[i]);
        ide.undo_stack[i] = NULL;
    }
    ide.undo_count = ide.undo_pos + 1;

    if (ide.undo_count >= MAX_UNDO_STATES) {
        g_free(ide.undo_stack[0]);
        memmove(&ide.undo_stack[0], &ide.undo_stack[1],
                sizeof(char *) * (MAX_UNDO_STATES - 1));
        ide.undo_count = MAX_UNDO_STATES - 1;
        ide.undo_pos = ide.undo_count - 1;
    }

    ide.undo_stack[ide.undo_count] = g_strdup(current);
    ide.undo_pos = ide.undo_count;
    ide.undo_count++;
    g_free(current);
}

void undo_code_action(void) {
    if (!ide.code_buffer || ide.undo_pos <= 0) {
        log_console("[EDITAR] No hay más acciones para deshacer.");
        return;
    }
    ide.undo_pos--;
    ide.applying_history = true;
    gtk_text_buffer_set_text(ide.code_buffer, ide.undo_stack[ide.undo_pos], -1);
    ide.applying_history = false;
    highlight_source_syntax_geany();
    log_console("[EDITAR] Deshacer aplicado en el código.");
}

void redo_code_action(void) {
    if (!ide.code_buffer || ide.undo_pos + 1 >= ide.undo_count) {
        log_console("[EDITAR] No hay más acciones para rehacer.");
        return;
    }
    ide.undo_pos++;
    ide.applying_history = true;
    gtk_text_buffer_set_text(ide.code_buffer, ide.undo_stack[ide.undo_pos], -1);
    ide.applying_history = false;
    highlight_source_syntax_geany();
    log_console("[EDITAR] Rehacer aplicado en el código.");
}

void register_project_element(ProjectItemType kind, const char *name, const char *path) {
    if (!name || name[0] == '\0') return;
    for (int i = 0; i < ide.item_count; i++) {
        if (ide.items[i].kind == kind && strcmp(ide.items[i].name, name) == 0) {
            if (path && path[0] != '\0') {
                snprintf(ide.items[i].path, sizeof(ide.items[i].path), "%s", path);
            }
            return;
        }
    }
    if (ide.item_count < MAX_PROJECT_ITEMS) {
        ProjectElement *el = &ide.items[ide.item_count++];
        el->kind = kind;
        snprintf(el->name, sizeof(el->name), "%s", name);
        snprintf(el->path, sizeof(el->path), "%s", path ? path : "");
    }
}

void refresh_project_tree(void) {
    if (!ide.project_store) return;
    gtk_tree_store_clear(ide.project_store);

    GtkTreeIter root;
    gtk_tree_store_append(ide.project_store, &root, NULL);
    gtk_tree_store_set(ide.project_store, &root, 0, ide.project_name, 1, -1, -1);

    GtkTreeIter cat_forms, cat_db, cat_rep, cat_src, cat_other;
    gtk_tree_store_append(ide.project_store, &cat_forms, &root);
    gtk_tree_store_set(ide.project_store, &cat_forms, 0, "Formularios", 1, -1, -1);

    gtk_tree_store_append(ide.project_store, &cat_db, &root);
    gtk_tree_store_set(ide.project_store, &cat_db, 0, "Bases de Datos", 1, -1, -1);

    gtk_tree_store_append(ide.project_store, &cat_rep, &root);
    gtk_tree_store_set(ide.project_store, &cat_rep, 0, "Reportes", 1, -1, -1);

    gtk_tree_store_append(ide.project_store, &cat_src, &root);
    gtk_tree_store_set(ide.project_store, &cat_src, 0, "Código Fuente", 1, -1, -1);

    gtk_tree_store_append(ide.project_store, &cat_other, &root);
    gtk_tree_store_set(ide.project_store, &cat_other, 0, "Otros Elementos", 1, -1, -1);

    for (int i = 0; i < ide.item_count; i++) {
        GtkTreeIter *parent = &cat_other;
        if (ide.items[i].kind == PROJ_ITEM_FORM) parent = &cat_forms;
        else if (ide.items[i].kind == PROJ_ITEM_DB || ide.items[i].kind == PROJ_ITEM_TABLE) parent = &cat_db;
        else if (ide.items[i].kind == PROJ_ITEM_REPORT) parent = &cat_rep;
        else if (ide.items[i].kind == PROJ_ITEM_C_FILE || ide.items[i].kind == PROJ_ITEM_CPP_FILE) parent = &cat_src;

        GtkTreeIter item_iter;
        gtk_tree_store_append(ide.project_store, &item_iter, parent);
        gtk_tree_store_set(ide.project_store, &item_iter, 0, ide.items[i].name, 1, i, -1);
    }

    if (ide.project_tree) {
        gtk_tree_view_expand_all(GTK_TREE_VIEW(ide.project_tree));
    }
}

static void on_project_row_activated(GtkTreeView *tree_view, GtkTreePath *path,
                                     GtkTreeViewColumn *column, gpointer user_data) {
    (void)column;
    (void)user_data;
    GtkTreeModel *model = gtk_tree_view_get_model(tree_view);
    GtkTreeIter iter;
    if (!gtk_tree_model_get_iter(model, &iter, path)) return;

    int idx = -1;
    gtk_tree_model_get(model, &iter, 1, &idx, -1);
    if (idx < 0 || idx >= ide.item_count) return;

    ProjectElement *el = &ide.items[idx];
    if (el->kind == PROJ_ITEM_TABLE) {
        open_db_table_data_dialog(el->name);
    } else if (el->kind == PROJ_ITEM_DB) {
        open_database_designer(NULL, NULL);
    } else if (el->kind == PROJ_ITEM_FORM) {
        if (designer_notebook) gtk_notebook_set_current_page(GTK_NOTEBOOK(designer_notebook), 0);
        if (ide.canvas_area) gtk_widget_grab_focus(ide.canvas_area);
        log_console("[PROYECTO] Formulario activo en el diseñador.");
    } else if (el->path[0] != '\0') {
        gchar *contents = NULL;
        gsize len = 0;
        if (g_file_get_contents(el->path, &contents, &len, NULL)) {
            ide.applying_history = true;
            gtk_text_buffer_set_text(ide.code_buffer, contents, (gint)len);
            ide.applying_history = false;
            push_code_undo_snapshot();
            g_free(contents);
            snprintf(ide.current_source_path, sizeof(ide.current_source_path), "%s", el->path);
            if (designer_notebook) gtk_notebook_set_current_page(GTK_NOTEBOOK(designer_notebook), 1);
            if (ide.code_view) gtk_widget_grab_focus(ide.code_view);
            log_console("[PROYECTO] Archivo cargado en la pestaña Código.");
        }
    }
}

void add_project_item_dialog(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Agregar Elemento al Proyecto",
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "_Agregar", GTK_RESPONSE_OK,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        NULL
    );
    GtkWidget *box = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Formulario");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Archivo C (.c)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Archivo C++ (.cpp)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Reporte");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Otro elemento");
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 1);

    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Nombre del elemento (ej. modulo.c)");

    gtk_box_pack_start(GTK_BOX(box), gtk_label_new("Tipo:"), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(box), combo, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(box), gtk_label_new("Nombre:"), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(box), entry, FALSE, FALSE, 4);
    gtk_widget_show_all(dlg);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        const char *name = gtk_entry_get_text(GTK_ENTRY(entry));
        int sel = gtk_combo_box_get_active(GTK_COMBO_BOX(combo));
        ProjectItemType kind = PROJ_ITEM_OTHER;
        if (sel == 0) kind = PROJ_ITEM_FORM;
        else if (sel == 1) kind = PROJ_ITEM_C_FILE;
        else if (sel == 2) kind = PROJ_ITEM_CPP_FILE;
        else if (sel == 3) kind = PROJ_ITEM_REPORT;

        if (name && *name) {
            char full[512];
            snprintf(full, sizeof(full), "%s/%s",
                     ide.project_dir[0] ? ide.project_dir : ".", name);
            if (kind == PROJ_ITEM_C_FILE || kind == PROJ_ITEM_CPP_FILE) {
                FILE *fp = fopen(full, "w");
                if (fp) {
                    fprintf(fp, "// %s\n#include <stdio.h>\n", name);
                    fclose(fp);
                }
            }
            register_project_element(kind, name, full);
            refresh_project_tree();
            log_console("[PROYECTO] Elemento agregado.");
        }
    }
    gtk_widget_destroy(dlg);
}

void remove_selected_project_item(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    if (!ide.project_tree) return;
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(ide.project_tree));
    GtkTreeModel *model;
    GtkTreeIter iter;
    if (!gtk_tree_selection_get_selected(sel, &model, &iter)) return;

    int idx = -1;
    gtk_tree_model_get(model, &iter, 1, &idx, -1);
    if (idx < 0 || idx >= ide.item_count) return;

    for (int i = idx; i < ide.item_count - 1; i++) {
        ide.items[i] = ide.items[i + 1];
    }
    ide.item_count--;
    refresh_project_tree();
    log_console("[PROYECTO] Elemento eliminado del árbol.");
}

static GdkPixbuf *load_svg_icon_pixbuf(int size) {
    const char *candidates[] = {
        "vcgtk3.svg",
        "./vcgtk3.svg",
        "assets/vcgtk3.svg",
        "icons/vcgtk3.svg",
        NULL
    };

    for (int i = 0; candidates[i] != NULL; i++) {
        if (g_file_test(candidates[i], G_FILE_TEST_EXISTS)) {
            GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(candidates[i], size, size, TRUE, NULL);
            if (pix) return pix;
        }
    }
    return NULL;
}

static void apply_app_icon(GtkWindow *win) {
    if (!win) return;
    GdkPixbuf *icon = load_svg_icon_pixbuf(128);
    if (icon) {
        gtk_window_set_icon(win, icon);
        g_object_unref(icon);
    } else {
        log_console("[ICONO] No se encontró o no se pudo cargar vcgtk3.svg.");
    }
}

void apply_ide_theme(bool dark) {
    ide.dark_theme = dark;
    GtkCssProvider *provider = gtk_css_provider_new();
    const char *css = dark ?
        "window, textview, textview text, treeview { background-color: #1e222a; color: #e6e9ef; }"
        "button, entry { background-color: #2b303b; color: #e6e9ef; border-color: #3e4554; }"
        :
        "window, textview, textview text, treeview { background-color: #ffffff; color: #1f2328; }"
        "button, entry { background-color: #f6f8fa; color: #1f2328; border-color: #d0d7de; }";

    gtk_css_provider_load_from_data(provider, css, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(provider);
    if (ide.canvas_area) gtk_widget_queue_draw(ide.canvas_area);
}

void on_toggle_theme_clicked(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    apply_ide_theme(!ide.dark_theme);
    log_console(ide.dark_theme ? "[TEMA] Modo oscuro activado." : "[TEMA] Modo claro activado.");
}

void show_about_dialog(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    GtkWidget *about = gtk_about_dialog_new();
    gtk_window_set_transient_for(GTK_WINDOW(about), GTK_WINDOW(ide.window));
    gtk_about_dialog_set_program_name(GTK_ABOUT_DIALOG(about), "Visual -C-GTK3");
    gtk_about_dialog_set_version(GTK_ABOUT_DIALOG(about), "v2.10");
    gtk_about_dialog_set_comments(GTK_ABOUT_DIALOG(about),
        "Visual -C-GTK3 v2.10 desarrolado por Alan Rodriguez <taketoalan@gmail.com> "
        "@OpenCode Big Pickle y @Gemini AI");

    GdkPixbuf *logo = load_svg_icon_pixbuf(96);
    if (logo) {
        gtk_about_dialog_set_logo(GTK_ABOUT_DIALOG(about), logo);
        g_object_unref(logo);
    }

    gtk_dialog_run(GTK_DIALOG(about));
    gtk_widget_destroy(about);
}

void highlight_source_syntax_geany(void) {
    if (!ide.code_buffer || !tag_keyword || !tag_string || !tag_comment) return;

    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(ide.code_buffer, &start, &end);
    gtk_text_buffer_remove_tag(ide.code_buffer, tag_keyword, &start, &end);
    gtk_text_buffer_remove_tag(ide.code_buffer, tag_string, &start, &end);
    gtk_text_buffer_remove_tag(ide.code_buffer, tag_comment, &start, &end);

    gchar *text = gtk_text_buffer_get_text(ide.code_buffer, &start, &end, FALSE);
    if (!text) return;

    static const char *kw[] = {
        "int", "char", "void", "return", "if", "else", "for", "while",
        "struct", "typedef", "enum", "static", "const", "NULL", "TRUE", "FALSE",
        "GtkWidget", "GtkWindow", "GtkFixed", "GtkToggleButton", "GtkComboBox", "GtkComboBoxText",
        "gtk_init", "gtk_window_new", "gtk_main", "gtk_main_quit", "sqlite3_open", "sqlite3_exec",
        NULL
    };

    for (int k = 0; kw[k] != NULL; k++) {
        const char *p = text;
        size_t klen = strlen(kw[k]);
        while ((p = strstr(p, kw[k])) != NULL) {
            glong s_off = g_utf8_pointer_to_offset(text, p);
            glong e_off = s_off + (glong)g_utf8_strlen(kw[k], -1);
            GtkTextIter ts, te;
            gtk_text_buffer_get_iter_at_offset(ide.code_buffer, &ts, s_off);
            gtk_text_buffer_get_iter_at_offset(ide.code_buffer, &te, e_off);
            gtk_text_buffer_apply_tag(ide.code_buffer, tag_keyword, &ts, &te);
            p += klen;
        }
    }

    const char *p = text;
    while (*p) {
        if (p[0] == '/' && p[1] == '/') {
            const char *nl = strchr(p, '\n');
            const char *cend = nl ? nl : (text + strlen(text));
            GtkTextIter ts, te;
            gtk_text_buffer_get_iter_at_offset(ide.code_buffer, &ts, g_utf8_pointer_to_offset(text, p));
            gtk_text_buffer_get_iter_at_offset(ide.code_buffer, &te, g_utf8_pointer_to_offset(text, cend));
            gtk_text_buffer_apply_tag(ide.code_buffer, tag_comment, &ts, &te);
            p = cend;
        } else if (*p == '"') {
            const char *q = p + 1;
            while (*q) {
                if (*q == '\\' && q[1]) { q += 2; continue; }
                if (*q == '"') { q++; break; }
                q++;
            }
            GtkTextIter ts, te;
            gtk_text_buffer_get_iter_at_offset(ide.code_buffer, &ts, g_utf8_pointer_to_offset(text, p));
            gtk_text_buffer_get_iter_at_offset(ide.code_buffer, &te, g_utf8_pointer_to_offset(text, q));
            gtk_text_buffer_apply_tag(ide.code_buffer, tag_string, &ts, &te);
            p = q;
        } else {
            p++;
        }
    }

    g_free(text);
}

void on_code_buffer_changed_syntax(GtkTextBuffer *buffer, gpointer user_data) {
    (void)buffer;
    (void)user_data;
    if (!ide.applying_history) {
        push_code_undo_snapshot();
    }
    highlight_source_syntax_geany();
}

void clear_code_error_highlights(void) {
    if (!ide.code_buffer || !tag_error) return;
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(ide.code_buffer, &start, &end);
    gtk_text_buffer_remove_tag(ide.code_buffer, tag_error, &start, &end);
}

void highlight_code_error_line(int line_num, const char *detail) {
    if (!ide.code_buffer || !tag_error || line_num < 1) return;
    GtkTextIter start, end;
    gtk_text_buffer_get_iter_at_line(ide.code_buffer, &start, line_num - 1);
    end = start;
    if (!gtk_text_iter_ends_line(&end)) {
        gtk_text_iter_forward_to_line_end(&end);
    }
    gtk_text_buffer_apply_tag(ide.code_buffer, tag_error, &start, &end);
    if (detail && *detail) {
        char msg[256];
        snprintf(msg, sizeof(msg), "[ERROR LÍNEA %d] %s", line_num, detail);
        log_console(msg);
    }
}

void suggest_fix_for_error(const char *err_line, const char *lang) {
    (void)lang;
    if (!err_line) return;
    if (strstr(err_line, "gtk/gtk.h")) {
        log_console("[SUGERENCIA] Verifica tener instalado libgtk-3-dev y pkg-config --cflags --libs gtk+-3.0");
    } else if (strstr(err_line, "sqlite3.h")) {
        log_console("[SUGERENCIA] Instala libsqlite3-dev y enlaza con -lsqlite3");
    } else if (strstr(err_line, "expected ';'")) {
        log_console("[SUGERENCIA] Revisa si falta un punto y coma ';' al final de la instrucción anterior.");
    }
}

void save_as_source_dialog(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    GtkWidget *chooser = gtk_file_chooser_dialog_new(
        "Guardar Código Fuente",
        GTK_WINDOW(ide.window),
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Guardar", GTK_RESPONSE_ACCEPT,
        NULL
    );
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(chooser), TRUE);
    const char *def_name = (strcmp(ide.language, "C++") == 0) ? "main.cpp" : "main.c";
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(chooser), def_name);

    if (gtk_dialog_run(GTK_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
        char *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
        if (filename) {
            GtkTextIter start, end;
            gtk_text_buffer_get_bounds(ide.code_buffer, &start, &end);
            gchar *txt = gtk_text_buffer_get_text(ide.code_buffer, &start, &end, FALSE);
            FILE *fp = fopen(filename, "w");
            if (fp) {
                fputs(txt ? txt : "", fp);
                fclose(fp);
                gchar *base = g_path_get_basename(filename);
                snprintf(ide.current_source_path, sizeof(ide.current_source_path), "%s", filename);
                register_project_element(
                    (strcmp(ide.language, "C++") == 0) ? PROJ_ITEM_CPP_FILE : PROJ_ITEM_C_FILE,
                    base,
                    filename
                );
                g_free(base);
                refresh_project_tree();
                log_console("[GUARDAR] Código fuente guardado.");
            }
            g_free(txt);
            g_free(filename);
        }
    }
    gtk_widget_destroy(chooser);
}

void create_new_project_dialog(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Nuevo Proyecto",
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "_Crear", GTK_RESPONSE_OK,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        NULL
    );
    GtkWidget *box = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(entry), "mi_proyecto_gtk3");
    gtk_box_pack_start(GTK_BOX(box), gtk_label_new("Nombre del proyecto:"), FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(box), entry, FALSE, FALSE, 6);
    gtk_widget_show_all(dlg);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        const char *pname = gtk_entry_get_text(GTK_ENTRY(entry));
        if (pname && *pname) {
            const char *base_root = "Visual-C-GTK3_Proyectos";
            mkdir(base_root, 0755);

            snprintf(ide.project_name, sizeof(ide.project_name), "%s", pname);
            snprintf(ide.project_dir, sizeof(ide.project_dir), "%s/%s", base_root, pname);
            mkdir(ide.project_dir, 0755);

            ide.item_count = 0;
            register_project_element(PROJ_ITEM_FORM, "Formulario Principal", "");

            char dbp[512];
            snprintf(dbp, sizeof(dbp), "%s/datos.db", ide.project_dir);
            connect_project_db(dbp);

            init_default_form();
            generate_c_code_from_form();
            refresh_project_tree();

            char log_msg[600];
            snprintf(log_msg, sizeof(log_msg), "[PROYECTO] Nuevo proyecto creado en %s", ide.project_dir);
            log_console(log_msg);
        }
    }
    gtk_widget_destroy(dlg);
}

void open_project_dialog(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    GtkWidget *chooser = gtk_file_chooser_dialog_new(
        "Abrir Archivo de Proyecto (.c / .cpp / .db)",
        GTK_WINDOW(ide.window),
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Abrir", GTK_RESPONSE_ACCEPT,
        NULL
    );
    if (gtk_dialog_run(GTK_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
        char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
        if (fn) {
            if (g_str_has_suffix(fn, ".db")) {
                connect_project_db(fn);
            } else {
                gchar *buf = NULL;
                gsize len = 0;
                if (g_file_get_contents(fn, &buf, &len, NULL)) {
                    ide.applying_history = true;
                    gtk_text_buffer_set_text(ide.code_buffer, buf, (gint)len);
                    ide.applying_history = false;
                    push_code_undo_snapshot();
                    g_free(buf);
                    gchar *base = g_path_get_basename(fn);
                    snprintf(ide.current_source_path, sizeof(ide.current_source_path), "%s", fn);
                    register_project_element(PROJ_ITEM_C_FILE, base, fn);
                    g_free(base);
                    refresh_project_tree();
                    log_console("[ABRIR] Archivo cargado en la pestaña Código.");
                }
            }
            g_free(fn);
        }
    }
    gtk_widget_destroy(chooser);
}

void compile_and_run_project(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    clear_code_error_highlights();

    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(ide.code_buffer, &start, &end);
    gchar *code = gtk_text_buffer_get_text(ide.code_buffer, &start, &end, FALSE);

    bool is_cpp = (strcmp(ide.language, "C++") == 0);
    const char *src_file = is_cpp ? "/tmp/vc_build_temp.cpp" : "/tmp/vc_build_temp.c";
    const char *bin_file = "/tmp/vc_build_app";

    FILE *fp = fopen(src_file, "w");
    if (!fp) {
        log_console("[BUILD] No se pudo escribir el archivo temporal.");
        g_free(code);
        return;
    }
    fputs(code ? code : "", fp);
    fclose(fp);
    g_free(code);

    char cmd[2048];
    snprintf(cmd, sizeof(cmd),
             "%s -Wall -Wextra %s $(pkg-config --cflags --libs gtk+-3.0) -lsqlite3 -o %s 2>&1",
             is_cpp ? "g++" : "gcc", src_file, bin_file);

    FILE *pipe = popen(cmd, "r");
    if (!pipe) {
        log_console("[BUILD] Error al invocar el compilador.");
        return;
    }

    char line[1024];
    bool has_error = false;
    while (fgets(line, sizeof(line), pipe) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        log_console(line);
        if (strstr(line, "error:")) {
            has_error = true;
            int ln = 0;
            const char *p = line;
            while (*p) {
                if (p[0] == ':' && g_ascii_isdigit(p[1])) {
                    ln = atoi(p + 1);
                    break;
                }
                p++;
            }
            highlight_code_error_line(ln, line);
            suggest_fix_for_error(line, ide.language);
        }
    }
    int status = pclose(pipe);

    if (status == 0 && !has_error) {
        log_console("[BUILD] Compilación exitosa. Ejecutando aplicación...");
        char run_cmd[512];
        snprintf(run_cmd, sizeof(run_cmd), "%s &", bin_file);
        if (system(run_cmd) == -1) {
            log_console("[BUILD] No se pudo lanzar el ejecutable.");
        }
    } else {
        log_console("[BUILD] Compilación fallida. Revisa los errores en consola.");
    }
}

static void on_palette_add_clicked(GtkWidget *widget, gpointer data) {
    (void)widget;
    ControlType type = (ControlType)GPOINTER_TO_INT(data);
    int offset = (ide.control_count % 8) * 16;
    add_control_to_form(type, 40 + offset, 40 + offset, NULL);
    generate_c_code_from_form();
    if (designer_notebook) gtk_notebook_set_current_page(GTK_NOTEBOOK(designer_notebook), 0);
    char buf[128];
    snprintf(buf, sizeof(buf), "[DISEÑADOR] Agregado control tipo %d.", (int)type);
    log_console(buf);
}

static void on_generate_code_clicked(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    generate_c_code_from_form();
    if (designer_notebook) gtk_notebook_set_current_page(GTK_NOTEBOOK(designer_notebook), 1);
    if (ide.code_view) gtk_widget_grab_focus(ide.code_view);
    log_console("[CÓDIGO] Código fuente generado en la pestaña Código.");
}

static void on_lang_changed(GtkComboBoxText *combo, gpointer data) {
    (void)data;
    gchar *active = gtk_combo_box_text_get_active_text(combo);
    if (active) {
        snprintf(ide.language, sizeof(ide.language), "%s", active);
        g_free(active);
        generate_c_code_from_form();
        char buf[128];
        snprintf(buf, sizeof(buf), "[LENGUAJE] Cambiado a %s.", ide.language);
        log_console(buf);
    }
}

static void on_undo_code_clicked(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    undo_code_action();
}

static void on_redo_code_clicked(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    redo_code_action();
}

static void on_view_code_tab_clicked(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    if (designer_notebook) gtk_notebook_set_current_page(GTK_NOTEBOOK(designer_notebook), 1);
    if (ide.code_view) gtk_widget_grab_focus(ide.code_view);
}

static void on_view_console_tab_clicked(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    if (ide.console_view) gtk_widget_grab_focus(ide.console_view);
}

static void on_window_destroy(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    if (ide.db) {
        sqlite3_close(ide.db);
        ide.db = NULL;
    }
    for (int i = 0; i < ide.undo_count; i++) {
        g_free(ide.undo_stack[i]);
        ide.undo_stack[i] = NULL;
    }
    gtk_main_quit();
}

void populate_gtk3_palette(void) {
    if (!ide.palette_box) return;

    GList *children = gtk_container_get_children(GTK_CONTAINER(ide.palette_box));
    for (GList *l = children; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    typedef struct {
        const char *category;
        const char *title;
        ControlType type;
    } PaletteEntry;

    static const PaletteEntry entries[] = {
        {"Básicos y Botones", "Etiqueta (GtkLabel)", CTRL_LABEL},
        {"Básicos y Botones", "Botón (GtkButton)", CTRL_BUTTON},
        {"Básicos y Botones", "Botón Toggle (GtkToggleButton)", CTRL_TOGGLEBUTTON},
        {"Básicos y Botones", "Casilla (GtkCheckButton)", CTRL_CHECKBOX},
        {"Básicos y Botones", "Opción Radio (GtkRadioButton)", CTRL_RADIOBUTTON},
        {"Básicos y Botones", "Enlace (GtkLinkButton)", CTRL_LINKBUTTON},
        {"Básicos y Botones", "Interruptor (GtkSwitch)", CTRL_SWITCH},

        {"Entrada y Selección", "Campo Texto (GtkEntry)", CTRL_ENTRY},
        {"Entrada y Selección", "Búsqueda (GtkSearchEntry)", CTRL_SEARCHENTRY},
        {"Entrada y Selección", "Numérico (GtkSpinButton)", CTRL_SPINBUTTON},
        {"Entrada y Selección", "Deslizador (GtkScale)", CTRL_SCALE},
        {"Entrada y Selección", "Lista Combo (GtkComboBoxText)", CTRL_COMBOBOX},
        {"Entrada y Selección", "Selector Color (GtkColorButton)", CTRL_COLORBUTTON},
        {"Entrada y Selección", "Selector Fuente (GtkFontButton)", CTRL_FONTBUTTON},
        {"Entrada y Selección", "Selector Archivo (GtkFileChooserButton)", CTRL_FILECHOOSER},
        {"Entrada y Selección", "Calendario (GtkCalendar)", CTRL_CALENDAR},

        {"Visualización e Indicadores", "Área Texto (GtkTextView)", CTRL_TEXTVIEW},
        {"Visualización e Indicadores", "Tabla/Lista (GtkTreeView)", CTRL_TREEVIEW},
        {"Visualización e Indicadores", "Imagen (GtkImage)", CTRL_IMAGE},
        {"Visualización e Indicadores", "Barra Progreso (GtkProgressBar)", CTRL_PROGRESSBAR},
        {"Visualización e Indicadores", "Cargando (GtkSpinner)", CTRL_SPINNER},
        {"Visualización e Indicadores", "Barra Estado (GtkStatusbar)", CTRL_STATUSBAR},
        {"Visualización e Indicadores", "Barra Info (GtkInfoBar)", CTRL_INFOBAR},

        {"Contenedores y Separadores", "Marco (GtkFrame)", CTRL_FRAME},
        {"Contenedores y Separadores", "Caja (GtkBox)", CTRL_BOX},
        {"Contenedores y Separadores", "Cuadrícula (GtkGrid)", CTRL_GRID},
        {"Contenedores y Separadores", "Pestañas (GtkNotebook)", CTRL_NOTEBOOK},
        {"Contenedores y Separadores", "Scroll (GtkScrolledWindow)", CTRL_SCROLLEDWINDOW},
        {"Contenedores y Separadores", "Desplegable (GtkExpander)", CTRL_EXPANDER},
        {"Contenedores y Separadores", "Separador H (GtkSeparator)", CTRL_HSEPARATOR},
        {"Contenedores y Separadores", "Separador V (GtkSeparator)", CTRL_VSEPARATOR}
    };

    const char *current_cat = NULL;
    GtkWidget *cat_box = NULL;

    for (size_t i = 0; i < sizeof(entries) / sizeof(entries[0]); i++) {
        if (!current_cat || strcmp(current_cat, entries[i].category) != 0) {
            current_cat = entries[i].category;
            GtkWidget *exp = gtk_expander_new(current_cat);
            gtk_expander_set_expanded(GTK_EXPANDER(exp), TRUE);
            cat_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
            gtk_container_set_border_width(GTK_CONTAINER(cat_box), 3);
            gtk_container_add(GTK_CONTAINER(exp), cat_box);
            gtk_box_pack_start(GTK_BOX(ide.palette_box), exp, FALSE, FALSE, 2);
        }

        GtkWidget *btn = gtk_button_new();
        gtk_widget_set_tooltip_text(btn, entries[i].title);

        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GdkPixbuf *pix = create_control_icon_pixbuf(entries[i].type, 20);
        GtkWidget *img = gtk_image_new_from_pixbuf(pix);
        if (pix) g_object_unref(pix);

        GtkWidget *lbl = gtk_label_new(entries[i].title);
        gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);

        gtk_box_pack_start(GTK_BOX(row), img, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);
        gtk_container_add(GTK_CONTAINER(btn), row);

        g_signal_connect(btn, "clicked", G_CALLBACK(on_palette_add_clicked),
                         GINT_TO_POINTER(entries[i].type));
        gtk_box_pack_start(GTK_BOX(cat_box), btn, FALSE, FALSE, 0);
    }

    gtk_widget_show_all(ide.palette_box);
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);

    memset(&ide, 0, sizeof(ide));
    snprintf(ide.project_name, sizeof(ide.project_name), "Proyecto_GTK3");
    snprintf(ide.language, sizeof(ide.language), "C");
    ide.selected_control_idx = -1;
    ide.undo_pos = -1;
    ide.dark_theme = false;

    ide.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(ide.window), "Visual-C-GTK3 v2.10");
    gtk_window_set_default_size(GTK_WINDOW(ide.window), 1320, 860);
    apply_app_icon(GTK_WINDOW(ide.window));
    g_signal_connect(ide.window, "destroy", G_CALLBACK(on_window_destroy), NULL);

    GtkWidget *main_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(ide.window), main_vbox);

    /* Barra de menús estilo Geany */
    GtkWidget *menubar = gtk_menu_bar_new();

    GtkWidget *m_file = gtk_menu_item_new_with_label("Archivo");
    GtkWidget *menu_file = gtk_menu_new();
    GtkWidget *mi_new = gtk_menu_item_new_with_label("Nuevo proyecto");
    GtkWidget *mi_open = gtk_menu_item_new_with_label("Abrir");
    GtkWidget *mi_save = gtk_menu_item_new_with_label("Guardar como...");
    GtkWidget *mi_quit = gtk_menu_item_new_with_label("Salir");
    g_signal_connect(mi_new, "activate", G_CALLBACK(create_new_project_dialog), NULL);
    g_signal_connect(mi_open, "activate", G_CALLBACK(open_project_dialog), NULL);
    g_signal_connect(mi_save, "activate", G_CALLBACK(save_as_source_dialog), NULL);
    g_signal_connect(mi_quit, "activate", G_CALLBACK(on_window_destroy), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_file), mi_new);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_file), mi_open);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_file), mi_save);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_file), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_file), mi_quit);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(m_file), menu_file);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), m_file);

    GtkWidget *m_edit = gtk_menu_item_new_with_label("Editar");
    GtkWidget *menu_edit = gtk_menu_new();
    GtkWidget *mi_undo = gtk_menu_item_new_with_label("Deshacer");
    GtkWidget *mi_redo = gtk_menu_item_new_with_label("Rehacer");
    g_signal_connect(mi_undo, "activate", G_CALLBACK(on_undo_code_clicked), NULL);
    g_signal_connect(mi_redo, "activate", G_CALLBACK(on_redo_code_clicked), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_edit), mi_undo);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_edit), mi_redo);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(m_edit), menu_edit);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), m_edit);

    GtkWidget *m_view = gtk_menu_item_new_with_label("Ver");
    GtkWidget *menu_view = gtk_menu_new();
    GtkWidget *mi_tab_code = gtk_menu_item_new_with_label("Enfocar Pestaña Código");
    GtkWidget *mi_tab_cons = gtk_menu_item_new_with_label("Enfocar Consola");
    GtkWidget *mi_theme = gtk_menu_item_new_with_label("Alternar Tema Claro / Oscuro");
    g_signal_connect(mi_tab_code, "activate", G_CALLBACK(on_view_code_tab_clicked), NULL);
    g_signal_connect(mi_tab_cons, "activate", G_CALLBACK(on_view_console_tab_clicked), NULL);
    g_signal_connect(mi_theme, "activate", G_CALLBACK(on_toggle_theme_clicked), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_view), mi_tab_code);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_view), mi_tab_cons);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_view), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_view), mi_theme);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(m_view), menu_view);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), m_view);

    GtkWidget *m_proj = gtk_menu_item_new_with_label("Proyecto");
    GtkWidget *menu_proj = gtk_menu_new();
    GtkWidget *mi_add_el = gtk_menu_item_new_with_label("Agregar elemento...");
    GtkWidget *mi_del_el = gtk_menu_item_new_with_label("Eliminar elemento seleccionado");
    g_signal_connect(mi_add_el, "activate", G_CALLBACK(add_project_item_dialog), NULL);
    g_signal_connect(mi_del_el, "activate", G_CALLBACK(remove_selected_project_item), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_proj), mi_add_el);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_proj), mi_del_el);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(m_proj), menu_proj);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), m_proj);

    GtkWidget *m_build = gtk_menu_item_new_with_label("Construir");
    GtkWidget *menu_build = gtk_menu_new();
    GtkWidget *mi_gen = gtk_menu_item_new_with_label("Generar código desde formulario");
    GtkWidget *mi_run = gtk_menu_item_new_with_label("Compilar y ejecutar");
    g_signal_connect(mi_gen, "activate", G_CALLBACK(on_generate_code_clicked), NULL);
    g_signal_connect(mi_run, "activate", G_CALLBACK(compile_and_run_project), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_build), mi_gen);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_build), mi_run);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(m_build), menu_build);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), m_build);

    GtkWidget *m_db = gtk_menu_item_new_with_label("Base de Datos");
    GtkWidget *menu_db = gtk_menu_new();
    GtkWidget *mi_db_open = gtk_menu_item_new_with_label("Administrar BD SQLite3...");
    GtkWidget *mi_tbl_new = gtk_menu_item_new_with_label("Diseñador de tablas...");
    GtkWidget *mi_rep = gtk_menu_item_new_with_label("Generar reporte HTML...");
    g_signal_connect(mi_db_open, "activate", G_CALLBACK(open_database_designer), NULL);
    g_signal_connect(mi_tbl_new, "activate", G_CALLBACK(open_db_table_designer), NULL);
    g_signal_connect(mi_rep, "activate", G_CALLBACK(generate_sqlite_report), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_db), mi_db_open);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_db), mi_tbl_new);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_db), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_db), mi_rep);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(m_db), menu_db);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), m_db);

    GtkWidget *m_help = gtk_menu_item_new_with_label("Ayuda");
    GtkWidget *menu_help = gtk_menu_new();
    GtkWidget *mi_about = gtk_menu_item_new_with_label("Acerca de");
    g_signal_connect(mi_about, "activate", G_CALLBACK(show_about_dialog), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu_help), mi_about);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(m_help), menu_help);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), m_help);

    gtk_box_pack_start(GTK_BOX(main_vbox), menubar, FALSE, FALSE, 0);

    /* Barra de herramientas */
    GtkWidget *toolbar = gtk_toolbar_new();
    gtk_toolbar_set_style(GTK_TOOLBAR(toolbar), GTK_TOOLBAR_BOTH_HORIZ);

    GtkToolItem *tb_new = gtk_tool_button_new(NULL, "Nuevo");
    GtkToolItem *tb_open = gtk_tool_button_new(NULL, "Abrir");
    GtkToolItem *tb_save = gtk_tool_button_new(NULL, "Guardar");
    GtkToolItem *tb_gen = gtk_tool_button_new(NULL, "Generar");
    GtkToolItem *tb_run = gtk_tool_button_new(NULL, "Ejecutar");
    GtkToolItem *tb_db = gtk_tool_button_new(NULL, "BD");
    GtkToolItem *tb_tbl = gtk_tool_button_new(NULL, "Tablas");
    GtkToolItem *tb_rep = gtk_tool_button_new(NULL, "Reporte");
    GtkToolItem *tb_theme = gtk_tool_button_new(NULL, "Tema");
    GtkToolItem *tb_about = gtk_tool_button_new(NULL, "Acerca de");

    g_signal_connect(tb_new, "clicked", G_CALLBACK(create_new_project_dialog), NULL);
    g_signal_connect(tb_open, "clicked", G_CALLBACK(open_project_dialog), NULL);
    g_signal_connect(tb_save, "clicked", G_CALLBACK(save_as_source_dialog), NULL);
    g_signal_connect(tb_gen, "clicked", G_CALLBACK(on_generate_code_clicked), NULL);
    g_signal_connect(tb_run, "clicked", G_CALLBACK(compile_and_run_project), NULL);
    g_signal_connect(tb_db, "clicked", G_CALLBACK(open_database_designer), NULL);
    g_signal_connect(tb_tbl, "clicked", G_CALLBACK(open_db_table_designer), NULL);
    g_signal_connect(tb_rep, "clicked", G_CALLBACK(generate_sqlite_report), NULL);
    g_signal_connect(tb_theme, "clicked", G_CALLBACK(on_toggle_theme_clicked), NULL);
    g_signal_connect(tb_about, "clicked", G_CALLBACK(show_about_dialog), NULL);

    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_new, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_open, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_save, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), gtk_separator_tool_item_new(), -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_gen, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_run, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), gtk_separator_tool_item_new(), -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_db, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_tbl, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_rep, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), gtk_separator_tool_item_new(), -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_theme, -1);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_about, -1);

    GtkToolItem *tb_lang_item = gtk_tool_item_new();
    combo_lang = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo_lang), "C");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo_lang), "C++");
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo_lang), 0);
    g_signal_connect(combo_lang, "changed", G_CALLBACK(on_lang_changed), NULL);
    gtk_container_add(GTK_CONTAINER(tb_lang_item), combo_lang);
    gtk_toolbar_insert(GTK_TOOLBAR(toolbar), tb_lang_item, -1);

    gtk_box_pack_start(GTK_BOX(main_vbox), toolbar, FALSE, FALSE, 0);

    /* Panel dividido principal */
    GtkWidget *hpaned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_set_position(GTK_PANED(hpaned), 260);
    gtk_box_pack_start(GTK_BOX(main_vbox), hpaned, TRUE, TRUE, 0);

    GtkWidget *left_vpaned = gtk_paned_new(GTK_ORIENTATION_VERTICAL);
    gtk_paned_set_position(GTK_PANED(left_vpaned), 240);
    gtk_paned_pack1(GTK_PANED(hpaned), left_vpaned, FALSE, FALSE);

    /* Explorador de proyecto */
    GtkWidget *proj_frame = gtk_frame_new("Explorador de Proyecto");
    GtkWidget *proj_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_set_border_width(GTK_CONTAINER(proj_vbox), 4);
    gtk_container_add(GTK_CONTAINER(proj_frame), proj_vbox);

    ide.project_store = gtk_tree_store_new(2, G_TYPE_STRING, G_TYPE_INT);
    ide.project_tree = gtk_tree_view_new_with_model(GTK_TREE_MODEL(ide.project_store));
    GtkCellRenderer *renderer = gtk_cell_renderer_text_new();
    GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes("Elementos", renderer, "text", 0, NULL);
    gtk_tree_view_append_column(GTK_TREE_VIEW(ide.project_tree), col);
    g_signal_connect(ide.project_tree, "row-activated", G_CALLBACK(on_project_row_activated), NULL);

    GtkWidget *proj_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(proj_scroll), ide.project_tree);
    gtk_box_pack_start(GTK_BOX(proj_vbox), proj_scroll, TRUE, TRUE, 0);

    GtkWidget *proj_btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *btn_add_item = gtk_button_new_with_label("+ Elemento");
    GtkWidget *btn_del_item = gtk_button_new_with_label("- Quitar");
    g_signal_connect(btn_add_item, "clicked", G_CALLBACK(add_project_item_dialog), NULL);
    g_signal_connect(btn_del_item, "clicked", G_CALLBACK(remove_selected_project_item), NULL);
    gtk_box_pack_start(GTK_BOX(proj_btns), btn_add_item, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(proj_btns), btn_del_item, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(proj_vbox), proj_btns, FALSE, FALSE, 0);

    gtk_paned_pack1(GTK_PANED(left_vpaned), proj_frame, TRUE, FALSE);

    /* Paleta de controles GTK3 con imágenes */
    GtkWidget *pal_frame = gtk_frame_new("Controles GTK3");
    GtkWidget *pal_scroll = gtk_scrolled_window_new(NULL, NULL);
    ide.palette_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_set_border_width(GTK_CONTAINER(ide.palette_box), 6);
    gtk_container_add(GTK_CONTAINER(pal_scroll), ide.palette_box);
    gtk_container_add(GTK_CONTAINER(pal_frame), pal_scroll);
    populate_gtk3_palette();

    gtk_paned_pack2(GTK_PANED(left_vpaned), pal_frame, TRUE, FALSE);

    /* Derecha: (Diseñador con pestaña Código + Consola) al centro | Propiedades a la derecha */
    GtkWidget *right_hpaned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_set_position(GTK_PANED(right_hpaned), 760);
    gtk_paned_pack2(GTK_PANED(hpaned), right_hpaned, TRUE, FALSE);

    GtkWidget *center_vpaned = gtk_paned_new(GTK_ORIENTATION_VERTICAL);
    gtk_paned_set_position(GTK_PANED(center_vpaned), 540);
    gtk_paned_pack1(GTK_PANED(right_hpaned), center_vpaned, TRUE, FALSE);

    GtkWidget *canvas_frame = gtk_frame_new("Diseñador Visual");
    gtk_widget_set_size_request(canvas_frame, 420, 240);

    designer_notebook = gtk_notebook_new();
    ide.notebook = designer_notebook;
    gtk_container_add(GTK_CONTAINER(canvas_frame), designer_notebook);

    /* Pestaña 1: Diseñador Visual */
    GtkWidget *canvas_scroll = gtk_scrolled_window_new(NULL, NULL);
    ide.canvas_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(ide.canvas_area, 800, 500);
    gtk_widget_add_events(ide.canvas_area,
                          GDK_BUTTON_PRESS_MASK |
                          GDK_BUTTON_RELEASE_MASK |
                          GDK_POINTER_MOTION_MASK);
    g_signal_connect(ide.canvas_area, "draw", G_CALLBACK(draw_form_canvas), NULL);
    g_signal_connect(ide.canvas_area, "button-press-event", G_CALLBACK(on_canvas_button_press), NULL);
    g_signal_connect(ide.canvas_area, "motion-notify-event", G_CALLBACK(on_canvas_motion_notify), NULL);
    g_signal_connect(ide.canvas_area, "button-release-event", G_CALLBACK(on_canvas_button_release), NULL);
    gtk_container_add(GTK_CONTAINER(canvas_scroll), ide.canvas_area);
    gtk_notebook_append_page(GTK_NOTEBOOK(designer_notebook), canvas_scroll,
                             gtk_label_new("Diseñador Visual"));

    /* Pestaña 2: Ventana de Código */
    GtkWidget *code_scroll = gtk_scrolled_window_new(NULL, NULL);
    ide.code_view = gtk_text_view_new();
    ide.code_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(ide.code_view));
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(ide.code_view), TRUE);
    gtk_container_add(GTK_CONTAINER(code_scroll), ide.code_view);
    gtk_notebook_append_page(GTK_NOTEBOOK(designer_notebook), code_scroll,
                             gtk_label_new("Código"));

    tag_keyword = gtk_text_buffer_create_tag(ide.code_buffer, "kw",
        "foreground", "#1d4ed8", "weight", PANGO_WEIGHT_BOLD, NULL);
    tag_string = gtk_text_buffer_create_tag(ide.code_buffer, "str",
        "foreground", "#047857", NULL);
    tag_comment = gtk_text_buffer_create_tag(ide.code_buffer, "cmt",
        "foreground", "#6b7280", "style", PANGO_STYLE_ITALIC, NULL);
    tag_error = gtk_text_buffer_create_tag(ide.code_buffer, "err",
        "background", "#fee2e2", "foreground", "#991b1b", NULL);

    g_signal_connect(ide.code_buffer, "changed", G_CALLBACK(on_code_buffer_changed_syntax), NULL);

    gtk_paned_pack1(GTK_PANED(center_vpaned), canvas_frame, TRUE, FALSE);

    /* Consola en la parte inferior central */
    GtkWidget *cons_frame = gtk_frame_new("Consola");
    GtkWidget *cons_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_widget_set_size_request(cons_frame, 300, 110);
    ide.console_view = gtk_text_view_new();
    ide.console_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(ide.console_view));
    gtk_text_view_set_editable(GTK_TEXT_VIEW(ide.console_view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(ide.console_view), TRUE);
    gtk_container_add(GTK_CONTAINER(cons_scroll), ide.console_view);
    gtk_container_add(GTK_CONTAINER(cons_frame), cons_scroll);
    gtk_paned_pack2(GTK_PANED(center_vpaned), cons_frame, FALSE, FALSE);

    /* Columna derecha exclusiva: Propiedades y Señales */
    GtkWidget *prop_frame = gtk_frame_new("Propiedades y Señales");
    GtkWidget *prop_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_widget_set_size_request(prop_frame, 260, 220);
    ide.prop_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(ide.prop_grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(ide.prop_grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(ide.prop_grid), 8);
    gtk_container_add(GTK_CONTAINER(prop_scroll), ide.prop_grid);
    gtk_container_add(GTK_CONTAINER(prop_frame), prop_scroll);
    gtk_paned_pack2(GTK_PANED(right_hpaned), prop_frame, FALSE, FALSE);

    /* Inicialización */
    register_project_element(PROJ_ITEM_FORM, "Formulario Principal", "");
    connect_project_db("datos.db");
    init_default_form();
    generate_c_code_from_form();
    refresh_project_tree();
    apply_ide_theme(false);
    log_console("Visual-C-GTK3 v2.10 iniciado.");

    gtk_widget_show_all(ide.window);
    gtk_main();
    return 0;
}