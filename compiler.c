#include "ide.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static GtkTextTag *error_line_tag = NULL;

static void ensure_error_tag(void) {
    if (!error_line_tag && ide.code_buffer) {
        error_line_tag = gtk_text_buffer_create_tag(
            ide.code_buffer,
            "compiler_error_line",
            "background", "#5c1b1b",
            "foreground", "#ff9e9e",
            NULL
        );
    }
}

void clear_code_error_highlights(void) {
    if (!ide.code_buffer) return;
    ensure_error_tag();
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(ide.code_buffer, &start, &end);
    gtk_text_buffer_remove_tag(ide.code_buffer, error_line_tag, &start, &end);
}

void highlight_code_error_line(int line_num, const char *detail) {
    if (!ide.code_buffer || line_num < 1) return;
    ensure_error_tag();

    int total_lines = gtk_text_buffer_get_line_count(ide.code_buffer);
    if (line_num > total_lines) line_num = total_lines;

    GtkTextIter line_start, line_end;
    gtk_text_buffer_get_iter_at_line(ide.code_buffer, &line_start, line_num - 1);
    line_end = line_start;
    if (!gtk_text_iter_ends_line(&line_end)) {
        gtk_text_iter_forward_to_line_end(&line_end);
    }

    gtk_text_buffer_apply_tag(ide.code_buffer, error_line_tag, &line_start, &line_end);

    char msg[512];
    snprintf(msg, sizeof(msg), "[ERROR EN LÍNEA %d] %s", line_num, detail ? detail : "");
    log_console(msg);
}

void suggest_fix_for_error(const char *err_line, const char *lang) {
    if (!err_line) return;
    bool is_cpp = (strcmp(lang, "C++") == 0);

    if (strstr(err_line, "expected ';'")) {
        log_console("[SOLUCIÓN C / C++] Falta un punto y coma (;) al final de la instrucción anterior o en esa línea.");
    } else if (strstr(err_line, "was not declared in this scope") || strstr(err_line, "undeclared")) {
        log_console("[SOLUCIÓN C / C++] Identificador no declarado: verifica el nombre, mayúsculas/minúsculas o incluye la cabecera faltante.");
    } else if (strstr(err_line, "invalid conversion from 'void*'") || strstr(err_line, "cannot convert")) {
        if (is_cpp) {
            log_console("[SOLUCIÓN C++] En C++ convierte explícitamente el puntero, por ejemplo: static_cast<GtkWidget*>(ptr).");
        } else {
            log_console("[SOLUCIÓN C] Verifica el tipo del puntero o realiza un cast explícito (Tipo*) antes de asignar.");
        }
    } else if (strstr(err_line, "undefined reference")) {
        log_console("[SOLUCIÓN C / C++] Falta enlazar una biblioteca o definir la función; revisa $(pkg-config --libs gtk+-3.0 sqlite3).");
    } else if (strstr(err_line, "No such file or directory")) {
        log_console("[SOLUCIÓN C / C++] Archivo de cabecera no encontrado: verifica la ruta o instala el paquete -dev correspondiente.");
    } else if (strstr(err_line, "expected '}'")) {
        log_console("[SOLUCIÓN C / C++] Falta una llave de cierre '}' en un bloque, función o estructura.");
    }
}

static void load_source_if_exists(const char *dir_path) {
    char c_path[600], cpp_path[600], target[600] = {0};
    snprintf(c_path, sizeof(c_path), "%s/main.c", dir_path);
    snprintf(cpp_path, sizeof(cpp_path), "%s/main.cpp", dir_path);

    if (access(cpp_path, F_OK) == 0) {
        strcpy(ide.language, "C++");
        strcpy(target, cpp_path);
    } else if (access(c_path, F_OK) == 0) {
        strcpy(ide.language, "C");
        strcpy(target, c_path);
    }

    if (target[0] != '\0') {
        FILE *f = fopen(target, "r");
        if (f) {
            fseek(f, 0, SEEK_END);
            long len = ftell(f);
            rewind(f);
            if (len > 0) {
                char *buf = malloc((size_t)len + 1);
                if (buf) {
                    size_t read_n = fread(buf, 1, (size_t)len, f);
                    buf[read_n] = '\0';
                    gtk_text_buffer_set_text(ide.code_buffer, buf, -1);
                    free(buf);
                }
            }
            fclose(f);
        }
    }
}

static void resolve_project_db(const char *dir_path, const char *proj_name, char *out_db, size_t out_sz) {
    char candidate[600];
    snprintf(candidate, sizeof(candidate), "%s/%s.db", dir_path, proj_name);
    if (access(candidate, F_OK) == 0) {
        snprintf(out_db, out_sz, "%s", candidate);
        return;
    }

    snprintf(candidate, sizeof(candidate), "%s/datos.db", dir_path);
    if (access(candidate, F_OK) == 0) {
        snprintf(out_db, out_sz, "%s", candidate);
        return;
    }

    DIR *d = opendir(dir_path);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            size_t nlen = strlen(ent->d_name);
            if (nlen > 3 && strcmp(ent->d_name + nlen - 3, ".db") == 0) {
                snprintf(out_db, out_sz, "%s/%s", dir_path, ent->d_name);
                closedir(d);
                return;
            }
        }
        closedir(d);
    }

    snprintf(out_db, out_sz, "%s/%s.db", dir_path, proj_name);
}

void create_new_project_dialog(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Nuevo Proyecto C / C++",
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "Crear", GTK_RESPONSE_ACCEPT,
        "Cancelar", GTK_RESPONSE_CANCEL,
        NULL
    );

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);

    GtkWidget *name_entry = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(name_entry), "MiAppGTK");

    GtkWidget *lang_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(lang_combo), "C");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(lang_combo), "C++");
    gtk_combo_box_set_active(GTK_COMBO_BOX(lang_combo), 0);

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Nombre del Proyecto:"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), name_entry, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Lenguaje:"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), lang_combo, 1, 1, 1, 1);

    gtk_container_add(GTK_CONTAINER(content), grid);
    gtk_widget_show_all(dialog);

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        const char *pname = gtk_entry_get_text(GTK_ENTRY(name_entry));
        gchar *lang = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(lang_combo));

        if (strlen(pname) > 0) {
            strncpy(ide.project_name, pname, sizeof(ide.project_name) - 1);
            ide.project_name[sizeof(ide.project_name) - 1] = '\0';
            strncpy(ide.language, lang, sizeof(ide.language) - 1);
            ide.language[sizeof(ide.language) - 1] = '\0';
            snprintf(ide.project_dir, sizeof(ide.project_dir), "./%s", ide.project_name);
            mkdir(ide.project_dir, 0755);
            snprintf(ide.db_path, sizeof(ide.db_path), "%s/%s.db", ide.project_dir, ide.project_name);

            init_default_form();
            connect_project_db(ide.db_path);
            refresh_project_tree();
            generate_c_code_from_form();
            log_console("[PROYECTO] Nuevo proyecto inicializado.");
        }
        g_free(lang);
    }
    gtk_widget_destroy(dialog);
}

void open_project_dialog(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;

    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Abrir Proyecto",
        GTK_WINDOW(ide.window),
        GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Abrir", GTK_RESPONSE_ACCEPT,
        NULL
    );

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        char *folder = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        if (folder) {
            const char *base = strrchr(folder, '/');
            const char *pname = (base && *(base + 1) != '\0') ? (base + 1) : folder;

            strncpy(ide.project_dir, folder, sizeof(ide.project_dir) - 1);
            ide.project_dir[sizeof(ide.project_dir) - 1] = '\0';

            strncpy(ide.project_name, pname, sizeof(ide.project_name) - 1);
            ide.project_name[sizeof(ide.project_name) - 1] = '\0';

            init_default_form();
            resolve_project_db(ide.project_dir, ide.project_name, ide.db_path, sizeof(ide.db_path));
            connect_project_db(ide.db_path);
            load_source_if_exists(ide.project_dir);
            refresh_project_tree();

            log_console("[PROYECTO] Proyecto abierto:");
            log_console(ide.project_dir);
            g_free(folder);
        }
    }

    gtk_widget_destroy(dialog);
}

void compile_and_run_project(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    clear_code_error_highlights();

    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(ide.code_buffer, &start, &end);
    gchar *code = gtk_text_buffer_get_text(ide.code_buffer, &start, &end, FALSE);

    bool is_cpp = (strcmp(ide.language, "C++") == 0);
    char src_path[512], bin_path[512], cmd[1200];

    snprintf(src_path, sizeof(src_path), "%s/main.%s", ide.project_dir, is_cpp ? "cpp" : "c");
    snprintf(bin_path, sizeof(bin_path), "%s/%s_bin", ide.project_dir, ide.project_name);

    FILE *f = fopen(src_path, "w");
    if (f) {
        fputs(code, f);
        fclose(f);
    }
    g_free(code);

    log_console("[COMPILADOR] Compilando proyecto...");
    snprintf(cmd, sizeof(cmd),
        "%s \"%s\" -o \"%s\" $(pkg-config --cflags --libs gtk+-3.0 sqlite3) 2>&1",
        is_cpp ? "g++" : "gcc", src_path, bin_path);

    FILE *pipe = popen(cmd, "r");
    char line[256];
    bool has_error = false;
    while (pipe && fgets(line, sizeof(line), pipe)) {
        log_console(line);

        int parsed_line = 0;
        const char *after_file = strstr(line, ":");
        while (after_file) {
            int candidate_line = atoi(after_file + 1);
            if (candidate_line > 0) {
                parsed_line = candidate_line;
                break;
            }
            after_file = strstr(after_file + 1, ":");
        }

        if (strstr(line, "error:") != NULL) {
            has_error = true;
            if (parsed_line > 0) {
                highlight_code_error_line(parsed_line, line);
            }
            suggest_fix_for_error(line, ide.language);
        } else if (strstr(line, "warning:") != NULL && parsed_line > 0) {
            highlight_code_error_line(parsed_line, line);
            suggest_fix_for_error(line, ide.language);
        }
    }
    int status = pipe ? pclose(pipe) : -1;

    if (status == 0 && !has_error) {
        log_console("[COMPILADOR] Compilación exitosa. Ejecutando aplicación...");
        snprintf(cmd, sizeof(cmd), "\"%s\" &", bin_path);
        int r = system(cmd);
        (void)r;
    } else if (status == 0) {
        log_console("[COMPILADOR] Compilado con advertencias. Ejecutando...");
        snprintf(cmd, sizeof(cmd), "\"%s\" &", bin_path);
        int r = system(cmd);
        (void)r;
    } else {
        log_console("[COMPILADOR] Error de compilación.");
    }
}