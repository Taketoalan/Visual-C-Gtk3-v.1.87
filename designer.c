#include "ide.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void get_control_accent_rgb(ControlType type, double *r, double *g, double *b) {
    switch (type) {
        case CTRL_BUTTON:
        case CTRL_TOGGLEBUTTON:
        case CTRL_LINKBUTTON:
            *r = 0.16; *g = 0.45; *b = 0.85; break;
        case CTRL_CHECKBOX:
        case CTRL_RADIOBUTTON:
        case CTRL_SWITCH:
            *r = 0.11; *g = 0.62; *b = 0.42; break;
        case CTRL_ENTRY:
        case CTRL_SEARCHENTRY:
        case CTRL_SPINBUTTON:
        case CTRL_COMBOBOX:
        case CTRL_TEXTVIEW:
            *r = 0.85; *g = 0.52; *b = 0.12; break;
        case CTRL_FRAME:
        case CTRL_BOX:
        case CTRL_GRID:
        case CTRL_NOTEBOOK:
        case CTRL_SCROLLEDWINDOW:
        case CTRL_EXPANDER:
            *r = 0.45; *g = 0.30; *b = 0.78; break;
        default:
            *r = 0.35; *g = 0.42; *b = 0.52; break;
    }
}

GdkPixbuf *create_control_icon_pixbuf(ControlType type, int size) {
    if (size < 12) size = 20;
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(surf);

    double r = 0.2, g = 0.5, b = 0.8;
    get_control_accent_rgb(type, &r, &g, &b);

    cairo_set_source_rgba(cr, r, g, b, 0.18);
    cairo_rectangle(cr, 1, 1, size - 2, size - 2);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, r, g, b, 0.90);
    cairo_set_line_width(cr, 1.4);
    cairo_stroke(cr);

    cairo_set_source_rgba(cr, r, g, b, 1.0);
    cairo_set_line_width(cr, 1.5);
    double pad = size * 0.24;
    double w = size - pad * 2;
    double h = size - pad * 2;
    cairo_rectangle(cr, pad, pad + h * 0.2, w, h * 0.6);
    cairo_stroke(cr);

    cairo_destroy(cr);
    GdkPixbuf *pix = gdk_pixbuf_get_from_surface(surf, 0, 0, size, size);
    cairo_surface_destroy(surf);
    return pix;
}

const char *control_type_label(ControlType type) {
    switch (type) {
        case CTRL_LABEL: return "GtkLabel";
        case CTRL_BUTTON: return "GtkButton";
        case CTRL_TOGGLEBUTTON: return "GtkToggleButton";
        case CTRL_CHECKBOX: return "GtkCheckButton";
        case CTRL_RADIOBUTTON: return "GtkRadioButton";
        case CTRL_LINKBUTTON: return "GtkLinkButton";
        case CTRL_SWITCH: return "GtkSwitch";
        case CTRL_ENTRY: return "GtkEntry";
        case CTRL_SEARCHENTRY: return "GtkSearchEntry";
        case CTRL_SPINBUTTON: return "GtkSpinButton";
        case CTRL_SCALE: return "GtkScale";
        case CTRL_COMBOBOX: return "GtkComboBoxText";
        case CTRL_COLORBUTTON: return "GtkColorButton";
        case CTRL_FONTBUTTON: return "GtkFontButton";
        case CTRL_FILECHOOSER: return "GtkFileChooserButton";
        case CTRL_CALENDAR: return "GtkCalendar";
        case CTRL_TEXTVIEW: return "GtkTextView";
        case CTRL_TREEVIEW: return "GtkTreeView";
        case CTRL_IMAGE: return "GtkImage";
        case CTRL_PROGRESSBAR: return "GtkProgressBar";
        case CTRL_SPINNER: return "GtkSpinner";
        case CTRL_STATUSBAR: return "GtkStatusbar";
        case CTRL_INFOBAR: return "GtkInfoBar";
        case CTRL_FRAME: return "GtkFrame";
        case CTRL_BOX: return "GtkBox";
        case CTRL_GRID: return "GtkGrid";
        case CTRL_NOTEBOOK: return "GtkNotebook";
        case CTRL_SCROLLEDWINDOW: return "GtkScrolledWindow";
        case CTRL_EXPANDER: return "GtkExpander";
        case CTRL_HSEPARATOR: return "GtkHSeparator";
        case CTRL_VSEPARATOR: return "GtkVSeparator";
        default: return "GtkWidget";
    }
}

static const char *default_signal_for_type(ControlType type) {
    switch (type) {
        case CTRL_BUTTON:
        case CTRL_LINKBUTTON: return "clicked";
        case CTRL_TOGGLEBUTTON:
        case CTRL_CHECKBOX:
        case CTRL_RADIOBUTTON: return "toggled";
        case CTRL_SWITCH: return "state-set";
        case CTRL_ENTRY:
        case CTRL_SEARCHENTRY: return "activate";
        case CTRL_SPINBUTTON:
        case CTRL_SCALE:
        case CTRL_COMBOBOX:
        case CTRL_COLORBUTTON:
        case CTRL_FONTBUTTON:
        case CTRL_FILECHOOSER: return "changed";
        case CTRL_CALENDAR: return "day-selected";
        default: return "realize";
    }
}

void add_control_to_form(ControlType type, int x, int y, const char *custom_text) {
    if (ide.control_count >= MAX_CONTROLS) return;

    int idx = ide.control_count++;
    FormControl *c = &ide.controls[idx];
    memset(c, 0, sizeof(*c));
    c->type = type;
    c->x = x;
    c->y = y;
    c->width = (type == CTRL_TEXTVIEW || type == CTRL_TREEVIEW || type == CTRL_GRID || type == CTRL_NOTEBOOK) ? 180 : 130;
    c->height = (type == CTRL_TEXTVIEW || type == CTRL_TREEVIEW || type == CTRL_CALENDAR || type == CTRL_GRID) ? 90 : 34;

    snprintf(c->name, sizeof(c->name), "ctrl_%d", idx + 1);
    if (custom_text && *custom_text) {
        snprintf(c->text, sizeof(c->text), "%s", custom_text);
    } else {
        snprintf(c->text, sizeof(c->text), "%s %d", control_type_label(type), idx + 1);
    }
    snprintf(c->signal_name, sizeof(c->signal_name), "%s", default_signal_for_type(type));
    snprintf(c->callback_name, sizeof(c->callback_name), "on_%s_%s", c->name, c->signal_name);

    ide.selected_control_idx = idx;
    rebuild_properties_panel();
    if (ide.canvas_area) gtk_widget_queue_draw(ide.canvas_area);
}

void init_default_form(void) {
    ide.control_count = 0;
    ide.selected_control_idx = -1;
    add_control_to_form(CTRL_LABEL, 30, 25, "Bienvenido a Visual-C-GTK3");
    add_control_to_form(CTRL_ENTRY, 30, 75, "Texto inicial");
    add_control_to_form(CTRL_BUTTON, 30, 125, "Aceptar");
    ide.selected_control_idx = 2;
    rebuild_properties_panel();
    if (ide.canvas_area) gtk_widget_queue_draw(ide.canvas_area);
}

typedef struct {
    int ctrl_idx;
    GtkWidget *entry_name;
    GtkWidget *entry_text;
    GtkWidget *entry_x;
    GtkWidget *entry_y;
    GtkWidget *entry_w;
    GtkWidget *entry_h;
    GtkWidget *entry_signal;
    GtkWidget *entry_callback;
} PropEditorCtx;

static void on_apply_props_clicked(GtkWidget *btn, gpointer user_data) {
    (void)btn;
    PropEditorCtx *ctx = (PropEditorCtx *)user_data;
    if (!ctx || ctx->ctrl_idx < 0 || ctx->ctrl_idx >= ide.control_count) return;

    FormControl *c = &ide.controls[ctx->ctrl_idx];
    const char *n = gtk_entry_get_text(GTK_ENTRY(ctx->entry_name));
    const char *t = gtk_entry_get_text(GTK_ENTRY(ctx->entry_text));
    const char *sx = gtk_entry_get_text(GTK_ENTRY(ctx->entry_x));
    const char *sy = gtk_entry_get_text(GTK_ENTRY(ctx->entry_y));
    const char *sw = gtk_entry_get_text(GTK_ENTRY(ctx->entry_w));
    const char *sh = gtk_entry_get_text(GTK_ENTRY(ctx->entry_h));
    const char *sig = gtk_entry_get_text(GTK_ENTRY(ctx->entry_signal));
    const char *cb = gtk_entry_get_text(GTK_ENTRY(ctx->entry_callback));

    if (n && *n) snprintf(c->name, sizeof(c->name), "%s", n);
    if (t) snprintf(c->text, sizeof(c->text), "%s", t);
    if (sx) c->x = atoi(sx);
    if (sy) c->y = atoi(sy);
    if (sw && atoi(sw) > 10) c->width = atoi(sw);
    if (sh && atoi(sh) > 10) c->height = atoi(sh);
    if (sig && *sig) snprintf(c->signal_name, sizeof(c->signal_name), "%s", sig);
    if (cb && *cb) snprintf(c->callback_name, sizeof(c->callback_name), "%s", cb);

    generate_c_code_from_form();
    if (ide.canvas_area) gtk_widget_queue_draw(ide.canvas_area);
    log_console("[PROPIEDADES] Cambios aplicados al control.");
}

static void on_delete_selected_control(GtkWidget *btn, gpointer user_data) {
    (void)btn; (void)user_data;
    int idx = ide.selected_control_idx;
    if (idx < 0 || idx >= ide.control_count) return;

    for (int i = idx; i < ide.control_count - 1; i++) {
        ide.controls[i] = ide.controls[i + 1];
    }
    ide.control_count--;
    ide.selected_control_idx = (ide.control_count > 0) ? 0 : -1;
    rebuild_properties_panel();
    generate_c_code_from_form();
    if (ide.canvas_area) gtk_widget_queue_draw(ide.canvas_area);
    log_console("[DISEÑADOR] Control eliminado.");
}

static void add_prop_row(GtkGrid *grid, int row, const char *label_txt, GtkWidget *field) {
    GtkWidget *lbl = gtk_label_new(label_txt);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    gtk_grid_attach(grid, lbl, 0, row, 1, 1);
    gtk_widget_set_hexpand(field, TRUE);
    gtk_grid_attach(grid, field, 1, row, 1, 1);
}

void rebuild_properties_panel(void) {
    if (!ide.prop_grid) return;

    GList *children = gtk_container_get_children(GTK_CONTAINER(ide.prop_grid));
    for (GList *l = children; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    int idx = ide.selected_control_idx;
    if (idx < 0 || idx >= ide.control_count) {
        GtkWidget *empty_lbl = gtk_label_new("Selecciona un control en el Diseñador Visual.");
        gtk_label_set_line_wrap(GTK_LABEL(empty_lbl), TRUE);
        gtk_grid_attach(GTK_GRID(ide.prop_grid), empty_lbl, 0, 0, 2, 1);
        gtk_widget_show_all(ide.prop_grid);
        return;
    }

    FormControl *c = &ide.controls[idx];
    PropEditorCtx *ctx = g_new0(PropEditorCtx, 1);
    ctx->ctrl_idx = idx;
    g_object_set_data_full(G_OBJECT(ide.prop_grid), "prop-ctx", ctx, g_free);

    char buf[64];
    int r = 0;

    GtkWidget *type_lbl = gtk_label_new(control_type_label(c->type));
    gtk_widget_set_halign(type_lbl, GTK_ALIGN_START);
    add_prop_row(GTK_GRID(ide.prop_grid), r++, "Tipo:", type_lbl);

    ctx->entry_name = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(ctx->entry_name), c->name);
    add_prop_row(GTK_GRID(ide.prop_grid), r++, "Nombre:", ctx->entry_name);

    ctx->entry_text = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(ctx->entry_text), c->text);
    add_prop_row(GTK_GRID(ide.prop_grid), r++, "Texto:", ctx->entry_text);

    ctx->entry_x = gtk_entry_new();
    snprintf(buf, sizeof(buf), "%d", c->x);
    gtk_entry_set_text(GTK_ENTRY(ctx->entry_x), buf);
    add_prop_row(GTK_GRID(ide.prop_grid), r++, "X:", ctx->entry_x);

    ctx->entry_y = gtk_entry_new();
    snprintf(buf, sizeof(buf), "%d", c->y);
    gtk_entry_set_text(GTK_ENTRY(ctx->entry_y), buf);
    add_prop_row(GTK_GRID(ide.prop_grid), r++, "Y:", ctx->entry_y);

    ctx->entry_w = gtk_entry_new();
    snprintf(buf, sizeof(buf), "%d", c->width);
    gtk_entry_set_text(GTK_ENTRY(ctx->entry_w), buf);
    add_prop_row(GTK_GRID(ide.prop_grid), r++, "Ancho:", ctx->entry_w);

    ctx->entry_h = gtk_entry_new();
    snprintf(buf, sizeof(buf), "%d", c->height);
    gtk_entry_set_text(GTK_ENTRY(ctx->entry_h), buf);
    add_prop_row(GTK_GRID(ide.prop_grid), r++, "Alto:", ctx->entry_h);

    ctx->entry_signal = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(ctx->entry_signal), c->signal_name);
    add_prop_row(GTK_GRID(ide.prop_grid), r++, "Señal:", ctx->entry_signal);

    ctx->entry_callback = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(ctx->entry_callback), c->callback_name);
    add_prop_row(GTK_GRID(ide.prop_grid), r++, "Callback:", ctx->entry_callback);

    GtkWidget *btn_apply = gtk_button_new_with_label("Aplicar Propiedades");
    g_signal_connect(btn_apply, "clicked", G_CALLBACK(on_apply_props_clicked), ctx);
    gtk_grid_attach(GTK_GRID(ide.prop_grid), btn_apply, 0, r++, 2, 1);

    GtkWidget *btn_del = gtk_button_new_with_label("Eliminar Control");
    g_signal_connect(btn_del, "clicked", G_CALLBACK(on_delete_selected_control), NULL);
    gtk_grid_attach(GTK_GRID(ide.prop_grid), btn_del, 0, r++, 2, 1);

    gtk_widget_show_all(ide.prop_grid);
}

void generate_c_code_from_form(void) {
    if (!ide.code_buffer) return;

    GString *src = g_string_new("");
    g_string_append(src, "#include <gtk/gtk.h>\n#include <sqlite3.h>\n\n");

    for (int i = 0; i < ide.control_count; i++) {
        FormControl *c = &ide.controls[i];
        if (c->callback_name[0] != '\0') {
            g_string_append_printf(src,
                "static void %s(GtkWidget *widget, gpointer user_data) {\n"
                "    (void)widget; (void)user_data;\n"
                "    g_print(\"Evento [%%s] en %%s\\n\", \"%s\", \"%s\");\n"
                "}\n\n",
                c->callback_name, c->signal_name, c->name);
        }
    }

    g_string_append_printf(src,
        "int main(int argc, char *argv[]) {\n"
        "    gtk_init(&argc, &argv);\n\n"
        "    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);\n"
        "    gtk_window_set_title(GTK_WINDOW(win), \"%s\");\n"
        "    gtk_window_set_default_size(GTK_WINDOW(win), 640, 420);\n"
        "    g_signal_connect(win, \"destroy\", G_CALLBACK(gtk_main_quit), NULL);\n\n"
        "    GtkWidget *fixed = gtk_fixed_new();\n"
        "    gtk_container_add(GTK_CONTAINER(win), fixed);\n\n",
        ide.project_name[0] ? ide.project_name : "Ventana GTK3");

    for (int i = 0; i < ide.control_count; i++) {
        FormControl *c = &ide.controls[i];
        const char *create_expr = "gtk_label_new(txt)";
        switch (c->type) {
            case CTRL_LABEL: create_expr = "gtk_label_new(txt)"; break;
            case CTRL_BUTTON: create_expr = "gtk_button_new_with_label(txt)"; break;
            case CTRL_TOGGLEBUTTON: create_expr = "gtk_toggle_button_new_with_label(txt)"; break;
            case CTRL_CHECKBOX: create_expr = "gtk_check_button_new_with_label(txt)"; break;
            case CTRL_RADIOBUTTON: create_expr = "gtk_radio_button_new_with_label(NULL, txt)"; break;
            case CTRL_LINKBUTTON: create_expr = "gtk_link_button_new_with_label(\"https://gtk.org\", txt)"; break;
            case CTRL_SWITCH: create_expr = "gtk_switch_new()"; break;
            case CTRL_ENTRY: create_expr = "gtk_entry_new()"; break;
            case CTRL_SEARCHENTRY: create_expr = "gtk_search_entry_new()"; break;
            case CTRL_SPINBUTTON: create_expr = "gtk_spin_button_new_with_range(0, 100, 1)"; break;
            case CTRL_SCALE: create_expr = "gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1)"; break;
            case CTRL_COMBOBOX: create_expr = "gtk_combo_box_text_new()"; break;
            case CTRL_COLORBUTTON: create_expr = "gtk_color_button_new()"; break;
            case CTRL_FONTBUTTON: create_expr = "gtk_font_button_new()"; break;
            case CTRL_FILECHOOSER: create_expr = "gtk_file_chooser_button_new(txt, GTK_FILE_CHOOSER_ACTION_OPEN)"; break;
            case CTRL_CALENDAR: create_expr = "gtk_calendar_new()"; break;
            case CTRL_TEXTVIEW: create_expr = "gtk_text_view_new()"; break;
            case CTRL_TREEVIEW: create_expr = "gtk_tree_view_new()"; break;
            case CTRL_IMAGE: create_expr = "gtk_image_new_from_icon_name(\"image-x-generic\", GTK_ICON_SIZE_BUTTON)"; break;
            case CTRL_PROGRESSBAR: create_expr = "gtk_progress_bar_new()"; break;
            case CTRL_SPINNER: create_expr = "gtk_spinner_new()"; break;
            case CTRL_STATUSBAR: create_expr = "gtk_statusbar_new()"; break;
            case CTRL_INFOBAR: create_expr = "gtk_info_bar_new()"; break;
            case CTRL_FRAME: create_expr = "gtk_frame_new(txt)"; break;
            case CTRL_BOX: create_expr = "gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4)"; break;
            case CTRL_GRID: create_expr = "gtk_grid_new()"; break;
            case CTRL_NOTEBOOK: create_expr = "gtk_notebook_new()"; break;
            case CTRL_SCROLLEDWINDOW: create_expr = "gtk_scrolled_window_new(NULL, NULL)"; break;
            case CTRL_EXPANDER: create_expr = "gtk_expander_new(txt)"; break;
            case CTRL_HSEPARATOR: create_expr = "gtk_separator_new(GTK_ORIENTATION_HORIZONTAL)"; break;
            case CTRL_VSEPARATOR: create_expr = "gtk_separator_new(GTK_ORIENTATION_VERTICAL)"; break;
        }

        g_string_append_printf(src,
            "    {\n"
            "        const char *txt = \"%s\";\n"
            "        GtkWidget *w = %s;\n"
            "        gtk_widget_set_size_request(w, %d, %d);\n"
            "        gtk_fixed_put(GTK_FIXED(fixed), w, %d, %d);\n",
            c->text, create_expr, c->width, c->height, c->x, c->y);

        if (c->type == CTRL_ENTRY || c->type == CTRL_SEARCHENTRY) {
            g_string_append_printf(src, "        gtk_entry_set_text(GTK_ENTRY(w), txt);\n");
        }
        if (c->callback_name[0] != '\0' && c->signal_name[0] != '\0') {
            g_string_append_printf(src,
                "        g_signal_connect(w, \"%s\", G_CALLBACK(%s), NULL);\n",
                c->signal_name, c->callback_name);
        }
        g_string_append(src, "    }\n\n");
    }

    g_string_append(src,
        "    gtk_widget_show_all(win);\n"
        "    gtk_main();\n"
        "    return 0;\n"
        "}\n");

    ide.applying_history = true;
    gtk_text_buffer_set_text(ide.code_buffer, src->str, -1);
    ide.applying_history = false;
    push_code_undo_snapshot();
    highlight_source_syntax_geany();
    g_string_free(src, TRUE);
}

gboolean draw_form_canvas(GtkWidget *widget, cairo_t *cr, gpointer data) {
    (void)data;
    GtkAllocation alloc;
    gtk_widget_get_allocation(widget, &alloc);

    if (ide.dark_theme) {
        cairo_set_source_rgb(cr, 0.13, 0.15, 0.19);
    } else {
        cairo_set_source_rgb(cr, 0.96, 0.97, 0.98);
    }
    cairo_paint(cr);

    cairo_set_line_width(cr, 1.0);
    if (ide.dark_theme) {
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.06);
    } else {
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.06);
    }
    for (int gx = 0; gx < alloc.width; gx += 16) {
        cairo_move_to(cr, gx, 0);
        cairo_line_to(cr, gx, alloc.height);
    }
    for (int gy = 0; gy < alloc.height; gy += 16) {
        cairo_move_to(cr, 0, gy);
        cairo_line_to(cr, alloc.width, gy);
    }
    cairo_stroke(cr);

    for (int i = 0; i < ide.control_count; i++) {
        FormControl *c = &ide.controls[i];
        double r = 0.2, g = 0.5, b = 0.8;
        get_control_accent_rgb(c->type, &r, &g, &b);

        if (ide.dark_theme) {
            cairo_set_source_rgb(cr, 0.19, 0.22, 0.28);
        } else {
            cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
        }
        cairo_rectangle(cr, c->x, c->y, c->width, c->height);
        cairo_fill(cr);

        if (i == ide.selected_control_idx) {
            cairo_set_source_rgb(cr, 0.92, 0.25, 0.25);
            cairo_set_line_width(cr, 2.2);
        } else {
            cairo_set_source_rgb(cr, r, g, b);
            cairo_set_line_width(cr, 1.4);
        }
        cairo_rectangle(cr, c->x, c->y, c->width, c->height);
        cairo_stroke(cr);

        cairo_set_source_rgb(cr, r, g, b);
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 10.0);
        cairo_move_to(cr, c->x + 6, c->y + 13);
        cairo_show_text(cr, c->name);

        if (ide.dark_theme) {
            cairo_set_source_rgb(cr, 0.90, 0.92, 0.96);
        } else {
            cairo_set_source_rgb(cr, 0.12, 0.14, 0.18);
        }
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
        cairo_set_font_size(cr, 11.5);
        cairo_move_to(cr, c->x + 6, c->y + 27);
        cairo_show_text(cr, c->text);
    }

    return FALSE;
}

gboolean on_canvas_button_press(GtkWidget *widget, GdkEventButton *event, gpointer data) {
    (void)data;
    if (event->button != 1) return FALSE;

    int px = (int)event->x;
    int py = (int)event->y;
    int hit = -1;

    for (int i = ide.control_count - 1; i >= 0; i--) {
        FormControl *c = &ide.controls[i];
        if (px >= c->x && px <= c->x + c->width &&
            py >= c->y && py <= c->y + c->height) {
            hit = i;
            break;
        }
    }

    ide.selected_control_idx = hit;
    if (hit >= 0) {
        ide.dragging = true;
        ide.drag_offset_x = px - ide.controls[hit].x;
        ide.drag_offset_y = py - ide.controls[hit].y;
    } else {
        ide.dragging = false;
    }

    rebuild_properties_panel();
    gtk_widget_queue_draw(widget);
    return TRUE;
}

gboolean on_canvas_motion_notify(GtkWidget *widget, GdkEventMotion *event, gpointer data) {
    (void)data;
    if (!ide.dragging || ide.selected_control_idx < 0 ||
        ide.selected_control_idx >= ide.control_count) {
        return FALSE;
    }

    FormControl *c = &ide.controls[ide.selected_control_idx];
    int nx = (int)event->x - ide.drag_offset_x;
    int ny = (int)event->y - ide.drag_offset_y;
    if (nx < 0) nx = 0;
    if (ny < 0) ny = 0;
    c->x = (nx / 8) * 8;
    c->y = (ny / 8) * 8;

    rebuild_properties_panel();
    gtk_widget_queue_draw(widget);
    return TRUE;
}

gboolean on_canvas_button_release(GtkWidget *widget, GdkEventButton *event, gpointer data) {
    (void)widget; (void)event; (void)data;
    if (ide.dragging) {
        ide.dragging = false;
        generate_c_code_from_form();
    }
    return TRUE;
}