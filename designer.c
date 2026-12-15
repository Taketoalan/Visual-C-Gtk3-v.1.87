#include "ide.h"
#include <gdk/gdkkeysyms.h>
#include <stdio.h>
#include <string.h>

#define RESIZE_HANDLE_SIZE 10

typedef struct {
    ControlType type;
    const char *label;
    const char *icon_name;
    const char *prefix;
} ControlDef;

static const ControlDef control_defs[] = {
    { CTRL_BUTTON,        "GtkButton",        "insert-object",             "btn" },
    { CTRL_TOGGLEBUTTON,  "GtkToggleButton",  "media-playback-pause",      "tgl" },
    { CTRL_LABEL,         "GtkLabel",         "format-text-bold",          "lbl" },
    { CTRL_ENTRY,         "GtkEntry",         "insert-text",               "txt" },
    { CTRL_SEARCHENTRY,   "GtkSearchEntry",   "system-search",             "src" },
    { CTRL_TEXTVIEW,      "GtkTextView",      "accessories-text-editor",   "txv" },
    { CTRL_CHECKBUTTON,   "GtkCheckButton",   "emblem-default",            "chk" },
    { CTRL_RADIOBUTTON,   "GtkRadioButton",   "media-record",              "rad" },
    { CTRL_COMBOBOX,      "GtkComboBox",      "pan-down-symbolic",         "cmb" },
    { CTRL_COMBOBOX_TEXT, "GtkComboBoxText",  "pan-down-symbolic",         "cbt" },
    { CTRL_SPINBUTTON,    "GtkSpinButton",    "list-add",                  "spn" },
    { CTRL_PROGRESSBAR,  "GtkProgressBar",   "go-next",                   "prg" },
    { CTRL_LEVELBAR,      "GtkLevelBar",      "network-transmit-receive",  "lvl" },
    { CTRL_SCALE,         "GtkScale",         "preferences-system",        "scl" },
    { CTRL_SWITCH,        "GtkSwitch",        "system-shutdown",           "swt" },
    { CTRL_IMAGE,         "GtkImage",         "image-x-generic",           "img" },
    { CTRL_SPINNER,       "GtkSpinner",       "view-refresh",              "spg" },
    { CTRL_CALENDAR,      "GtkCalendar",      "x-office-calendar",         "cal" },
    { CTRL_TREEVIEW,      "GtkTreeView",      "view-list-symbolic",        "trv" },
    { CTRL_FRAME,         "GtkFrame",         "window-new",                "frm" },
    { CTRL_SEPARATOR,     "GtkSeparator",     "list-remove",               "sep" },
    { CTRL_LINKBUTTON,    "GtkLinkButton",    "emblem-shared",             "lnk" },
    { CTRL_VOLUMEBUTTON,  "GtkVolumeButton",  "audio-volume-high",         "vol" },
    { CTRL_COLORBUTTON,   "GtkColorButton",   "preferences-desktop-theme", "clr" }
};

static const char *common_widget_signals[] = {
    "realize",
    "unrealize",
    "map",
    "unmap",
    "show",
    "hide",
    "parent-set",
    "hierarchy-changed",
    "style-updated",
    "size-allocate",
    "destroy",
    "notify",
    "button-press-event",
    "button-release-event",
    "motion-notify-event",
    "scroll-event",
    "key-press-event",
    "key-release-event",
    "enter-notify-event",
    "leave-notify-event",
    "focus-in-event",
    "focus-out-event",
    "configure-event",
    "window-state-event",
    "visibility-notify-event",
    "proximity-in-event",
    "proximity-out-event",
    "drag-begin",
    "drag-end",
    "drag-data-get",
    "drag-data-received",
    "drag-drop",
    "drag-motion",
    "drag-leave",
    NULL
};

static struct {
    bool active;
    bool is_resizing;
    int control_idx;
    double start_root_x;
    double start_root_y;
    int orig_x;
    int orig_y;
    int orig_w;
    int orig_h;
} drag_state = { false, false, -1, 0, 0, 0, 0, 0, 0 };

static GtkCssProvider *designer_css = NULL;

static gboolean on_control_press(GtkWidget *widget, GdkEventButton *event, gpointer data);
static gboolean on_control_motion(GtkWidget *widget, GdkEventMotion *event, gpointer data);
static gboolean on_control_release(GtkWidget *widget, GdkEventButton *event, gpointer data);

static bool is_gboolean_signal(const char *sig_name) {
    if (!sig_name || *sig_name == '\0') return false;
    static const char *bool_signals[] = {
        "state-set",
        "button-press-event",
        "button-release-event",
        "motion-notify-event",
        "scroll-event",
        "key-press-event",
        "key-release-event",
        "enter-notify-event",
        "leave-notify-event",
        "focus-in-event",
        "focus-out-event",
        "configure-event",
        "window-state-event",
        "visibility-notify-event",
        "proximity-in-event",
        "proximity-out-event",
        "drag-drop",
        "drag-motion",
        "delete-event",
        "event",
        NULL
    };
    for (int i = 0; bool_signals[i] != NULL; i++) {
        if (strcmp(sig_name, bool_signals[i]) == 0) {
            return true;
        }
    }
    return false;
}

static void sync_active_form_controls(void) {
    if (ide.active_form_idx < 0 || ide.active_form_idx >= ide.form_count) return;
    FormItem *f = &ide.forms[ide.active_form_idx];
    f->control_count = ide.control_count;
    for (int i = 0; i < ide.control_count; i++) {
        f->controls[i] = ide.controls[i];
    }
}

static void update_form_frame_header(void) {
    if (!ide.form_frame || ide.active_form_idx < 0 || ide.active_form_idx >= ide.form_count) return;
    FormItem *f = &ide.forms[ide.active_form_idx];
    char title[160];
    snprintf(title, sizeof(title), "%s (%dx%d)", f->name, f->width, f->height);
    gtk_frame_set_label(GTK_FRAME(ide.form_frame), title);
}

static void ensure_designer_css(void) {
    if (designer_css) return;
    designer_css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(designer_css,
        ".selected-control { outline: 2px dashed #3584e4; background-color: rgba(53, 132, 228, 0.08); }"
        ".resize-handle { background-color: #3584e4; border: 1px solid #ffffff; }",
        -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(designer_css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
}

static void highlight_selected_control(int selected_idx) {
    for (int i = 0; i < ide.control_count; i++) {
        GtkStyleContext *ctx = gtk_widget_get_style_context(ide.controls[i].widget);
        if (i == selected_idx) {
            gtk_style_context_add_class(ctx, "selected-control");
        } else {
            gtk_style_context_remove_class(ctx, "selected-control");
        }
    }
}

static GtkWidget* instantiate_gtk_widget(ControlType type, const char *text) {
    GtkWidget *w = NULL;
    switch (type) {
        case CTRL_BUTTON:       w = gtk_button_new_with_label(text); break;
        case CTRL_TOGGLEBUTTON: w = gtk_toggle_button_new_with_label(text); break;
        case CTRL_LABEL:        w = gtk_label_new(text); break;
        case CTRL_ENTRY:        w = gtk_entry_new(); gtk_entry_set_text(GTK_ENTRY(w), text); break;
        case CTRL_SEARCHENTRY:  w = gtk_search_entry_new(); gtk_entry_set_text(GTK_ENTRY(w), text); break;
        case CTRL_TEXTVIEW:     w = gtk_text_view_new(); break;
        case CTRL_CHECKBUTTON:  w = gtk_check_button_new_with_label(text); break;
        case CTRL_RADIOBUTTON:  w = gtk_radio_button_new_with_label(NULL, text); break;
        case CTRL_COMBOBOX: {
            GtkListStore *store = gtk_list_store_new(1, G_TYPE_STRING);
            GtkTreeIter iter;
            gtk_list_store_append(store, &iter);
            gtk_list_store_set(store, &iter, 0, text, -1);

            w = gtk_combo_box_new_with_model(GTK_TREE_MODEL(store));
            g_object_unref(store);

            GtkCellRenderer *renderer = gtk_cell_renderer_text_new();
            gtk_cell_layout_pack_start(GTK_CELL_LAYOUT(w), renderer, TRUE);
            gtk_cell_layout_add_attribute(GTK_CELL_LAYOUT(w), renderer, "text", 0);
            gtk_combo_box_set_active(GTK_COMBO_BOX(w), 0);
            break;
        }
        case CTRL_COMBOBOX_TEXT:
            w = gtk_combo_box_text_new();
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w), text);
            gtk_combo_box_set_active(GTK_COMBO_BOX(w), 0);
            break;
        case CTRL_SPINBUTTON:   w = gtk_spin_button_new_with_range(0, 100, 1); break;
        case CTRL_PROGRESSBAR:  w = gtk_progress_bar_new(); gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(w), 0.5); break;
        case CTRL_LEVELBAR:     w = gtk_level_bar_new_for_interval(0, 10); gtk_level_bar_set_value(GTK_LEVEL_BAR(w), 6); break;
        case CTRL_SCALE:        w = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1); break;
        case CTRL_SWITCH:       w = gtk_switch_new(); break;
        case CTRL_IMAGE:        w = gtk_image_new_from_icon_name("image-x-generic", GTK_ICON_SIZE_DIALOG); break;
        case CTRL_SPINNER:      w = gtk_spinner_new(); break;
        case CTRL_CALENDAR:     w = gtk_calendar_new(); break;
        case CTRL_TREEVIEW:     w = gtk_tree_view_new(); break;
        case CTRL_FRAME:        w = gtk_frame_new(text); break;
        case CTRL_SEPARATOR:    w = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL); break;
        case CTRL_LINKBUTTON:   w = gtk_link_button_new_with_label("https://gtk.org", text); break;
        case CTRL_VOLUMEBUTTON: w = gtk_volume_button_new(); break;
        case CTRL_COLORBUTTON:  w = gtk_color_button_new(); break;
    }
    if (w) gtk_widget_set_sensitive(w, FALSE);
    return w;
}

static GtkWidget* get_inner_control_widget(GtkWidget *ev_box) {
    GtkWidget *overlay = gtk_bin_get_child(GTK_BIN(ev_box));
    return gtk_bin_get_child(GTK_BIN(overlay));
}

static GtkWidget* build_control_wrapper(FormControl *fc, int idx) {
    GtkWidget *ev_box = gtk_event_box_new();
    gtk_event_box_set_above_child(GTK_EVENT_BOX(ev_box), TRUE);
    gtk_widget_add_events(ev_box,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
        GDK_POINTER_MOTION_MASK | GDK_ENTER_NOTIFY_MASK);

    GtkWidget *overlay = gtk_overlay_new();
    GtkWidget *inner = instantiate_gtk_widget(fc->type, fc->text);
    gtk_widget_set_size_request(inner, fc->width, fc->height);
    gtk_container_add(GTK_CONTAINER(overlay), inner);

    GtkWidget *handle = gtk_drawing_area_new();
    gtk_widget_set_size_request(handle, RESIZE_HANDLE_SIZE, RESIZE_HANDLE_SIZE);
    gtk_widget_set_halign(handle, GTK_ALIGN_END);
    gtk_widget_set_valign(handle, GTK_ALIGN_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(handle), "resize-handle");
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), handle);

    gtk_container_add(GTK_CONTAINER(ev_box), overlay);

    g_signal_connect(ev_box, "button-press-event", G_CALLBACK(on_control_press), GINT_TO_POINTER(idx));
    g_signal_connect(ev_box, "motion-notify-event", G_CALLBACK(on_control_motion), GINT_TO_POINTER(idx));
    g_signal_connect(ev_box, "button-release-event", G_CALLBACK(on_control_release), GINT_TO_POINTER(idx));

    return ev_box;
}

static void clear_canvas_widgets(void) {
    if (!ide.form_canvas) return;
    GList *children = gtk_container_get_children(GTK_CONTAINER(ide.form_canvas));
    for (GList *l = children; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);
    drag_state.active = false;
    drag_state.is_resizing = false;
    drag_state.control_idx = -1;
}

static void rebuild_canvas_from_form(FormItem *form) {
    ensure_designer_css();
    clear_canvas_widgets();

    ide.control_count = form->control_count;
    for (int i = 0; i < ide.control_count; i++) {
        ide.controls[i] = form->controls[i];
    }

    if (ide.form_canvas) {
        gtk_widget_set_size_request(ide.form_canvas, form->width, form->height);
    }
    update_form_frame_header();

    for (int i = 0; i < ide.control_count; i++) {
        FormControl *fc = &ide.controls[i];
        GtkWidget *ev_box = build_control_wrapper(fc, i);
        fc->widget = ev_box;
        form->controls[i].widget = ev_box;
        gtk_fixed_put(GTK_FIXED(ide.form_canvas), ev_box, fc->x, fc->y);
    }

    if (ide.form_canvas) {
        gtk_widget_show_all(ide.form_canvas);
    }

    ide.selected_control_idx = (ide.control_count > 0) ? 0 : -1;
    highlight_selected_control(ide.selected_control_idx);
    if (ide.selected_control_idx >= 0) {
        update_properties_inspector(ide.selected_control_idx);
    }
}

void init_default_form(void) {
    ide.form_count = 0;
    ide.active_form_idx = 0;

    FormItem *f = &ide.forms[ide.form_count++];
    memset(f, 0, sizeof(FormItem));
    snprintf(f->name, sizeof(f->name), "MainForm");
    snprintf(f->file_name, sizeof(f->file_name), "MainForm.form");
    f->width = 640;
    f->height = 480;
    update_form_frame_header();
}

void switch_to_form(int form_idx) {
    if (form_idx < 0 || form_idx >= ide.form_count) return;
    sync_active_form_controls();
    ide.active_form_idx = form_idx;
    rebuild_canvas_from_form(&ide.forms[form_idx]);
    generate_c_code_from_form();
    if (ide.notebook) {
        gtk_notebook_set_current_page(GTK_NOTEBOOK(ide.notebook), 0);
    }
    log_console("[FORMULARIO] Formulario activo cambiado a:");
    log_console(ide.forms[form_idx].file_name);
}

void add_new_form_dialog(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    if (ide.form_count >= MAX_FORMS) {
        log_console("[FORMULARIO] Se alcanzó el límite máximo de formularios.");
        return;
    }

    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Agregar Formulario",
        GTK_WINDOW(ide.window),
        GTK_DIALOG_MODAL,
        "Agregar", GTK_RESPONSE_ACCEPT,
        "Cancelar", GTK_RESPONSE_CANCEL,
        NULL
    );

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);

    char suggested[64];
    snprintf(suggested, sizeof(suggested), "Form%d", ide.form_count + 1);

    GtkWidget *name_entry = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(name_entry), suggested);

    GtkWidget *w_spin = gtk_spin_button_new_with_range(200, 1920, 10);
    GtkWidget *h_spin = gtk_spin_button_new_with_range(150, 1080, 10);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(w_spin), 640);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(h_spin), 480);

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Nombre del Formulario:"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), name_entry, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Ancho (px):"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), w_spin, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Alto (px):"), 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), h_spin, 1, 2, 1, 1);

    gtk_container_add(GTK_CONTAINER(content), grid);
    gtk_widget_show_all(dialog);

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        const char *raw_name = gtk_entry_get_text(GTK_ENTRY(name_entry));
        if (raw_name && strlen(raw_name) > 0) {
            sync_active_form_controls();

            FormItem *nf = &ide.forms[ide.form_count];
            memset(nf, 0, sizeof(FormItem));

            snprintf(nf->name, sizeof(nf->name), "%s", raw_name);
            char *dot = strstr(nf->name, ".form");
            if (dot) *dot = '\0';
            if (strlen(nf->name) == 0) {
                snprintf(nf->name, sizeof(nf->name), "Form%d", ide.form_count + 1);
            }

            snprintf(nf->file_name, sizeof(nf->file_name), "%s.form", nf->name);
            nf->width = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(w_spin));
            nf->height = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(h_spin));

            int new_idx = ide.form_count++;
            refresh_project_tree();
            switch_to_form(new_idx);
            log_console("[PROYECTO] Formulario agregado:");
            log_console(nf->file_name);
        }
    }

    gtk_widget_destroy(dialog);
}

static gboolean on_control_press(GtkWidget *widget, GdkEventButton *event, gpointer data) {
    if (event->button != 1) return FALSE;

    int idx = GPOINTER_TO_INT(data);
    FormControl *fc = &ide.controls[idx];

    ide.selected_control_idx = idx;
    highlight_selected_control(idx);
    update_properties_inspector(idx);
    if (ide.form_canvas) gtk_widget_grab_focus(ide.form_canvas);

    drag_state.active = true;
    drag_state.control_idx = idx;
    drag_state.start_root_x = event->x_root;
    drag_state.start_root_y = event->y_root;
    drag_state.orig_x = fc->x;
    drag_state.orig_y = fc->y;
    drag_state.orig_w = fc->width;
    drag_state.orig_h = fc->height;

    int alloc_w = gtk_widget_get_allocated_width(widget);
    int alloc_h = gtk_widget_get_allocated_height(widget);
    if (event->x >= alloc_w - RESIZE_HANDLE_SIZE - 4 && event->y >= alloc_h - RESIZE_HANDLE_SIZE - 4) {
        drag_state.is_resizing = true;
    } else {
        drag_state.is_resizing = false;
    }

    return TRUE;
}

static gboolean on_control_motion(GtkWidget *widget, GdkEventMotion *event, gpointer data) {
    int idx = GPOINTER_TO_INT(data);
    FormControl *fc = &ide.controls[idx];

    GdkWindow *win = gtk_widget_get_window(widget);
    if (win && !drag_state.active) {
        int alloc_w = gtk_widget_get_allocated_width(widget);
        int alloc_h = gtk_widget_get_allocated_height(widget);
        GdkCursor *cursor = NULL;
        if (event->x >= alloc_w - RESIZE_HANDLE_SIZE - 4 && event->y >= alloc_h - RESIZE_HANDLE_SIZE - 4) {
            cursor = gdk_cursor_new_from_name(gdk_display_get_default(), "se-resize");
        } else {
            cursor = gdk_cursor_new_from_name(gdk_display_get_default(), "move");
        }
        gdk_window_set_cursor(win, cursor);
        if (cursor) g_object_unref(cursor);
    }

    if (!drag_state.active || drag_state.control_idx != idx) return FALSE;

    int dx = (int)(event->x_root - drag_state.start_root_x);
    int dy = (int)(event->y_root - drag_state.start_root_y);

    if (drag_state.is_resizing) {
        int new_w = drag_state.orig_w + dx;
        int new_h = drag_state.orig_h + dy;
        if (new_w < 24) new_w = 24;
        if (new_h < 20) new_h = 20;

        fc->width = new_w;
        fc->height = new_h;

        GtkWidget *inner = get_inner_control_widget(fc->widget);
        gtk_widget_set_size_request(inner, fc->width, fc->height);
        gtk_widget_queue_resize(fc->widget);
    } else {
        int new_x = drag_state.orig_x + dx;
        int new_y = drag_state.orig_y + dy;
        if (new_x < 0) new_x = 0;
        if (new_y < 0) new_y = 0;

        fc->x = new_x;
        fc->y = new_y;

        gtk_fixed_move(GTK_FIXED(ide.form_canvas), fc->widget, fc->x, fc->y);
    }

    sync_active_form_controls();
    update_properties_inspector(idx);
    return TRUE;
}

static gboolean on_control_release(GtkWidget *widget, GdkEventButton *event, gpointer data) {
    (void)widget; (void)data;
    if (event->button == 1 && drag_state.active) {
        drag_state.active = false;
        drag_state.is_resizing = false;
        sync_active_form_controls();
        generate_c_code_from_form();
    }
    return TRUE;
}

static gboolean on_canvas_key_press(GtkWidget *widget, GdkEventKey *event, gpointer data) {
    (void)widget; (void)data;
    if (event->keyval == GDK_KEY_Delete || event->keyval == GDK_KEY_KP_Delete) {
        delete_selected_control();
        return TRUE;
    }
    return FALSE;
}

void delete_selected_control(void) {
    int idx = ide.selected_control_idx;
    if (idx < 0 || idx >= ide.control_count) {
        log_console("[DISEÑADOR] No hay ningún control seleccionado para borrar.");
        return;
    }

    if (drag_state.active && drag_state.control_idx == idx) {
        drag_state.active = false;
        drag_state.is_resizing = false;
        drag_state.control_idx = -1;
    }

    char deleted_name[64];
    snprintf(deleted_name, sizeof(deleted_name), "%s", ide.controls[idx].name);

    if (ide.controls[idx].widget && GTK_IS_WIDGET(ide.controls[idx].widget)) {
        gtk_widget_destroy(ide.controls[idx].widget);
    }

    for (int i = idx; i < ide.control_count - 1; i++) {
        ide.controls[i] = ide.controls[i + 1];
    }
    ide.control_count--;

    if (ide.control_count == 0) {
        ide.selected_control_idx = -1;
    } else if (idx >= ide.control_count) {
        ide.selected_control_idx = ide.control_count - 1;
    } else {
        ide.selected_control_idx = idx;
    }

    for (int i = 0; i < ide.control_count; i++) {
        GtkWidget *w = ide.controls[i].widget;
        if (w) {
            g_signal_handlers_disconnect_by_func(w, G_CALLBACK(on_control_press), NULL);
            g_signal_handlers_disconnect_by_func(w, G_CALLBACK(on_control_motion), NULL);
            g_signal_handlers_disconnect_by_func(w, G_CALLBACK(on_control_release), NULL);
            g_signal_connect(w, "button-press-event", G_CALLBACK(on_control_press), GINT_TO_POINTER(i));
            g_signal_connect(w, "motion-notify-event", G_CALLBACK(on_control_motion), GINT_TO_POINTER(i));
            g_signal_connect(w, "button-release-event", G_CALLBACK(on_control_release), GINT_TO_POINTER(i));
        }
    }

    highlight_selected_control(ide.selected_control_idx);
    if (ide.selected_control_idx >= 0) {
        update_properties_inspector(ide.selected_control_idx);
    }

    sync_active_form_controls();
    generate_c_code_from_form();
    log_console("[DISEÑADOR] Control eliminado:");
    log_console(deleted_name);
}

static void on_delete_control_clicked(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    delete_selected_control();
}

static void on_add_control_btn(GtkWidget *widget, gpointer data) {
    (void)widget;
    if (ide.control_count >= MAX_CONTROLS) return;
    ensure_designer_css();

    int def_idx = GPOINTER_TO_INT(data);
    int idx = ide.control_count++;
    FormControl *fc = &ide.controls[idx];

    fc->id = idx + 1;
    fc->type = control_defs[def_idx].type;
    snprintf(fc->name, sizeof(fc->name), "%s_%d", control_defs[def_idx].prefix, fc->id);
    snprintf(fc->text, sizeof(fc->text), "%s %d", control_defs[def_idx].label, fc->id);
    fc->signal_name[0] = '\0';
    fc->handler_name[0] = '\0';
    fc->x = 30 + (idx * 20) % 300;
    fc->y = 30 + (idx * 35) % 350;
    fc->width = (fc->type == CTRL_CALENDAR) ? 240 : 150;
    fc->height = (fc->type == CTRL_CALENDAR) ? 180 : 36;

    GtkWidget *ev_box = build_control_wrapper(fc, idx);
    fc->widget = ev_box;

    gtk_fixed_put(GTK_FIXED(ide.form_canvas), ev_box, fc->x, fc->y);
    gtk_widget_show_all(ev_box);

    ide.selected_control_idx = idx;
    highlight_selected_control(idx);
    update_properties_inspector(idx);
    sync_active_form_controls();
    generate_c_code_from_form();
    log_console("[DISEÑADOR] Control añadido al formulario.");
}

GtkWidget* create_toolbox_panel(void) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *lbl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(lbl), "<b>Controles GTK3 (24)</b>");
    gtk_box_pack_start(GTK_BOX(vbox), lbl, FALSE, FALSE, 2);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 4);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 4);

    int total = sizeof(control_defs) / sizeof(control_defs[0]);
    for (int i = 0; i < total; i++) {
        GtkWidget *btn = gtk_button_new();
        GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget *icon = gtk_image_new_from_icon_name(control_defs[i].icon_name, GTK_ICON_SIZE_BUTTON);
        GtkWidget *text = gtk_label_new(control_defs[i].label);
        gtk_label_set_ellipsize(GTK_LABEL(text), PANGO_ELLIPSIZE_END);
        gtk_box_pack_start(GTK_BOX(hbox), icon, FALSE, FALSE, 1);
        gtk_box_pack_start(GTK_BOX(hbox), text, FALSE, FALSE, 1);
        gtk_container_add(GTK_CONTAINER(btn), hbox);

        g_signal_connect(btn, "clicked", G_CALLBACK(on_add_control_btn), GINT_TO_POINTER(i));
        gtk_grid_attach(GTK_GRID(grid), btn, i % 2, i / 2, 1, 1);
    }

    gtk_container_add(GTK_CONTAINER(scroll), grid);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
    return vbox;
}

GtkWidget* create_form_designer_panel(void) {
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    ide.form_frame = gtk_frame_new("MainForm (640x480)");
    gtk_widget_set_halign(ide.form_frame, GTK_ALIGN_START);
    gtk_widget_set_valign(ide.form_frame, GTK_ALIGN_START);
    gtk_widget_set_margin_start(ide.form_frame, 15);
    gtk_widget_set_margin_top(ide.form_frame, 15);

    ide.form_canvas = gtk_fixed_new();
    gtk_widget_set_size_request(ide.form_canvas, 640, 480);
    gtk_widget_set_can_focus(ide.form_canvas, TRUE);
    gtk_widget_add_events(ide.form_canvas, GDK_KEY_PRESS_MASK | GDK_BUTTON_PRESS_MASK);
    g_signal_connect(ide.form_canvas, "key-press-event", G_CALLBACK(on_canvas_key_press), NULL);
    gtk_container_add(GTK_CONTAINER(ide.form_frame), ide.form_canvas);
    gtk_container_add(GTK_CONTAINER(scroll), ide.form_frame);
    return scroll;
}

static void append_signal_if_unique(GtkComboBoxText *combo, GHashTable *seen, const char *sig) {
    if (!sig || *sig == '\0') return;
    if (!g_hash_table_contains(seen, sig)) {
        gchar *key = g_strdup(sig);
        g_hash_table_add(seen, key);
        gtk_combo_box_text_append_text(combo, sig);
    }
}

static void append_signal_list(GtkComboBoxText *combo, GHashTable *seen, const char * const *list) {
    if (!list) return;
    for (int i = 0; list[i] != NULL; i++) {
        append_signal_if_unique(combo, seen, list[i]);
    }
}

static void populate_signals_for_control(GtkComboBoxText *combo, ControlType type, const char *current_sig) {
    gtk_combo_box_text_remove_all(combo);
    GHashTable *seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

    append_signal_if_unique(combo, seen, "(ninguna)");

    static const char *button_sigs[] = {
        "clicked", "pressed", "released", "enter", "leave", "activate", NULL
    };
    static const char *toggle_sigs[] = {
        "toggled", "clicked", "pressed", "released", "enter", "leave", "activate", NULL
    };
    static const char *entry_sigs[] = {
        "changed", "activate", "icon-press", "icon-release", "backspace",
        "copy-clipboard", "cut-clipboard", "paste-clipboard", "populate-popup",
        "insert-at-cursor", "delete-from-cursor", "move-cursor", NULL
    };
    static const char *textview_sigs[] = {
        "backspace", "copy-clipboard", "cut-clipboard", "paste-clipboard",
        "populate-popup", "insert-at-cursor", "delete-from-cursor", "move-cursor",
        "toggle-overwrite", NULL
    };
    static const char *combobox_sigs[] = {
        "changed", "format-entry-text", "move-active", "popup", "popdown", NULL
    };
    static const char *range_spin_sigs[] = {
        "value-changed", "change-value", "adjust-bounds", "move-slider",
        "wrapped", "output", "input", NULL
    };
    static const char *switch_sigs[] = {
        "state-set", "notify::active", "activate", NULL
    };
    static const char *calendar_sigs[] = {
        "day-selected", "day-selected-double-click", "month-changed",
        "next-month", "next-year", "prev-month", "prev-year", NULL
    };
    static const char *treeview_sigs[] = {
        "row-activated", "cursor-changed", "select-cursor-row",
        "toggle-cursor-row", "expand-collapse-cursor-row", "columns-changed",
        "move-cursor", NULL
    };
    static const char *linkbutton_sigs[] = {
        "activate-link", "clicked", NULL
    };
    static const char *colorbutton_sigs[] = {
        "color-set", "clicked", NULL
    };
    static const char *volumebutton_sigs[] = {
        "value-changed", "popup", "popdown", NULL
    };
    static const char *label_sigs[] = {
        "activate-link", "copy-clipboard", "move-cursor", "populate-popup", NULL
    };

    switch (type) {
        case CTRL_BUTTON:
            append_signal_list(combo, seen, button_sigs);
            break;
        case CTRL_TOGGLEBUTTON:
        case CTRL_CHECKBUTTON:
        case CTRL_RADIOBUTTON:
            append_signal_list(combo, seen, toggle_sigs);
            break;
        case CTRL_ENTRY:
        case CTRL_SEARCHENTRY:
            append_signal_list(combo, seen, entry_sigs);
            break;
        case CTRL_TEXTVIEW:
            append_signal_list(combo, seen, textview_sigs);
            break;
        case CTRL_COMBOBOX:
        case CTRL_COMBOBOX_TEXT:
            append_signal_list(combo, seen, combobox_sigs);
            break;
        case CTRL_SPINBUTTON:
        case CTRL_SCALE:
            append_signal_list(combo, seen, range_spin_sigs);
            break;
        case CTRL_SWITCH:
            append_signal_list(combo, seen, switch_sigs);
            break;
        case CTRL_CALENDAR:
            append_signal_list(combo, seen, calendar_sigs);
            break;
        case CTRL_TREEVIEW:
            append_signal_list(combo, seen, treeview_sigs);
            break;
        case CTRL_LINKBUTTON:
            append_signal_list(combo, seen, linkbutton_sigs);
            break;
        case CTRL_COLORBUTTON:
            append_signal_list(combo, seen, colorbutton_sigs);
            break;
        case CTRL_VOLUMEBUTTON:
            append_signal_list(combo, seen, volumebutton_sigs);
            break;
        case CTRL_LABEL:
            append_signal_list(combo, seen, label_sigs);
            break;
        case CTRL_PROGRESSBAR:
        case CTRL_LEVELBAR:
        case CTRL_IMAGE:
        case CTRL_SPINNER:
        case CTRL_FRAME:
        case CTRL_SEPARATOR:
            break;
    }

    append_signal_list(combo, seen, common_widget_signals);

    if (current_sig && strlen(current_sig) > 0) {
        append_signal_if_unique(combo, seen, current_sig);
        GtkTreeModel *model = gtk_combo_box_get_model(GTK_COMBO_BOX(combo));
        GtkTreeIter iter;
        int idx = 0;
        if (gtk_tree_model_get_iter_first(model, &iter)) {
            do {
                gchar *val = NULL;
                gtk_tree_model_get(model, &iter, 0, &val, -1);
                if (val && strcmp(val, current_sig) == 0) {
                    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), idx);
                    g_free(val);
                    g_hash_table_destroy(seen);
                    return;
                }
                g_free(val);
                idx++;
            } while (gtk_tree_model_iter_next(model, &iter));
        }
    }

    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
    g_hash_table_destroy(seen);
}

static void sanitize_c_identifier(const char *src, char *dst, size_t dst_sz) {
    size_t j = 0;
    if (!src || dst_sz == 0) {
        if (dst_sz > 0) dst[0] = '\0';
        return;
    }
    for (size_t i = 0; src[i] != '\0' && j + 1 < dst_sz; i++) {
        char c = src[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_') {
            if (j == 0 && (c >= '0' && c <= '9')) {
                dst[j++] = '_';
                if (j + 1 >= dst_sz) break;
            }
            dst[j++] = c;
        } else if (c == '-' || c == ':' || c == ' ') {
            dst[j++] = '_';
        }
    }
    dst[j] = '\0';
}

static void on_signal_combo_changed(GtkComboBox *combo, gpointer data) {
    (void)data;
    int idx = ide.selected_control_idx;
    if (idx < 0 || idx >= ide.control_count) return;

    gchar *sig = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(combo));
    if (!sig) return;

    if (strcmp(sig, "(ninguna)") != 0 && strlen(sig) > 0) {
        const char *cur_handler = gtk_entry_get_text(GTK_ENTRY(ide.prop_handler_entry));
        if (!cur_handler || strlen(cur_handler) == 0) {
            char clean_ctrl[64], clean_sig[64], suggested[136];
            sanitize_c_identifier(ide.controls[idx].name, clean_ctrl, sizeof(clean_ctrl));
            sanitize_c_identifier(sig, clean_sig, sizeof(clean_sig));
            snprintf(suggested, sizeof(suggested), "on_%s_%s", clean_ctrl, clean_sig);
            gtk_entry_set_text(GTK_ENTRY(ide.prop_handler_entry), suggested);
        }
    }
    g_free(sig);
}

static void on_apply_properties(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    int idx = ide.selected_control_idx;
    if (idx < 0 || idx >= ide.control_count) return;

    FormControl *fc = &ide.controls[idx];
    strncpy(fc->name, gtk_entry_get_text(GTK_ENTRY(ide.prop_name_entry)), sizeof(fc->name) - 1);
    fc->name[sizeof(fc->name) - 1] = '\0';
    strncpy(fc->text, gtk_entry_get_text(GTK_ENTRY(ide.prop_text_entry)), sizeof(fc->text) - 1);
    fc->text[sizeof(fc->text) - 1] = '\0';

    gchar *sel_sig = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(ide.prop_signal_combo));
    if (sel_sig && strcmp(sel_sig, "(ninguna)") != 0) {
        strncpy(fc->signal_name, sel_sig, sizeof(fc->signal_name) - 1);
        fc->signal_name[sizeof(fc->signal_name) - 1] = '\0';
    } else {
        fc->signal_name[0] = '\0';
    }
    if (sel_sig) g_free(sel_sig);

    const char *h_text = gtk_entry_get_text(GTK_ENTRY(ide.prop_handler_entry));
    if (strlen(fc->signal_name) > 0 && (!h_text || strlen(h_text) == 0)) {
        char c_ctrl[64], c_sig[64];
        sanitize_c_identifier(fc->name, c_ctrl, sizeof(c_ctrl));
        sanitize_c_identifier(fc->signal_name, c_sig, sizeof(c_sig));
        snprintf(fc->handler_name, sizeof(fc->handler_name), "on_%s_%s", c_ctrl, c_sig);
    } else {
        sanitize_c_identifier(h_text ? h_text : "", fc->handler_name, sizeof(fc->handler_name));
    }

    fc->x = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(ide.prop_x_spin));
    fc->y = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(ide.prop_y_spin));
    fc->width = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(ide.prop_w_spin));
    fc->height = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(ide.prop_h_spin));

    gtk_fixed_move(GTK_FIXED(ide.form_canvas), fc->widget, fc->x, fc->y);
    GtkWidget *child = get_inner_control_widget(fc->widget);
    gtk_widget_set_size_request(child, fc->width, fc->height);
    gtk_widget_queue_resize(fc->widget);

    if (GTK_IS_BUTTON(child)) gtk_button_set_label(GTK_BUTTON(child), fc->text);
    else if (GTK_IS_LABEL(child)) gtk_label_set_text(GTK_LABEL(child), fc->text);
    else if (GTK_IS_ENTRY(child)) gtk_entry_set_text(GTK_ENTRY(child), fc->text);
    else if (GTK_IS_FRAME(child)) gtk_frame_set_label(GTK_FRAME(child), fc->text);
    else if (GTK_IS_COMBO_BOX_TEXT(child)) {
        gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(child));
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(child), fc->text);
        gtk_combo_box_set_active(GTK_COMBO_BOX(child), 0);
    } else if (GTK_IS_COMBO_BOX(child)) {
        GtkTreeModel *model = gtk_combo_box_get_model(GTK_COMBO_BOX(child));
        if (GTK_IS_LIST_STORE(model)) {
            gtk_list_store_clear(GTK_LIST_STORE(model));
            GtkTreeIter iter;
            gtk_list_store_append(GTK_LIST_STORE(model), &iter);
            gtk_list_store_set(GTK_LIST_STORE(model), &iter, 0, fc->text, -1);
            gtk_combo_box_set_active(GTK_COMBO_BOX(child), 0);
        }
    }

    sync_active_form_controls();
    generate_c_code_from_form();
    log_console("[PROPIEDADES] Cambios aplicados al control.");
}

GtkWidget* create_properties_panel(void) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *lbl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(lbl), "<b>Propiedades del Elemento</b>");
    gtk_box_pack_start(GTK_BOX(vbox), lbl, FALSE, FALSE, 2);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 4);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 6);

    ide.prop_name_entry = gtk_entry_new();
    ide.prop_text_entry = gtk_entry_new();
    ide.prop_signal_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ide.prop_signal_combo), "(ninguna)");
    gtk_combo_box_set_active(GTK_COMBO_BOX(ide.prop_signal_combo), 0);
    g_signal_connect(ide.prop_signal_combo, "changed", G_CALLBACK(on_signal_combo_changed), NULL);

    ide.prop_handler_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ide.prop_handler_entry), "on_btn_1_clicked");

    ide.prop_x_spin = gtk_spin_button_new_with_range(0, 2000, 5);
    ide.prop_y_spin = gtk_spin_button_new_with_range(0, 2000, 5);
    ide.prop_w_spin = gtk_spin_button_new_with_range(10, 2000, 5);
    ide.prop_h_spin = gtk_spin_button_new_with_range(10, 2000, 5);

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Nombre:"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ide.prop_name_entry, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Texto:"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ide.prop_text_entry, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Señal:"), 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ide.prop_signal_combo, 1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Evento (Fn):"), 0, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ide.prop_handler_entry, 1, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Pos X:"), 0, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ide.prop_x_spin, 1, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Pos Y:"), 0, 5, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ide.prop_y_spin, 1, 5, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Ancho:"), 0, 6, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ide.prop_w_spin, 1, 6, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Alto:"), 0, 7, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ide.prop_h_spin, 1, 7, 1, 1);

    GtkWidget *btn_apply = gtk_button_new_with_label("Aplicar Propiedades");
    GtkWidget *btn_delete = gtk_button_new_with_label("Eliminar Control");
    g_signal_connect(btn_apply, "clicked", G_CALLBACK(on_apply_properties), NULL);
    g_signal_connect(btn_delete, "clicked", G_CALLBACK(on_delete_control_clicked), NULL);

    gtk_box_pack_start(GTK_BOX(vbox), grid, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(vbox), btn_apply, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(vbox), btn_delete, FALSE, FALSE, 2);
    return vbox;
}

void update_properties_inspector(int idx) {
    if (idx < 0 || idx >= ide.control_count) return;
    FormControl *fc = &ide.controls[idx];
    gtk_entry_set_text(GTK_ENTRY(ide.prop_name_entry), fc->name);
    gtk_entry_set_text(GTK_ENTRY(ide.prop_text_entry), fc->text);
    populate_signals_for_control(GTK_COMBO_BOX_TEXT(ide.prop_signal_combo), fc->type, fc->signal_name);
    gtk_entry_set_text(GTK_ENTRY(ide.prop_handler_entry), fc->handler_name);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ide.prop_x_spin), fc->x);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ide.prop_y_spin), fc->y);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ide.prop_w_spin), fc->width);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ide.prop_h_spin), fc->height);
}

void generate_c_code_from_form(void) {
    FormItem *active = (ide.active_form_idx >= 0 && ide.active_form_idx < ide.form_count)
        ? &ide.forms[ide.active_form_idx]
        : NULL;
    const char *win_title = active ? active->name : "Aplicacion Visual C GTK3";
    int win_w = active ? active->width : 640;
    int win_h = active ? active->height : 480;

    GString *code = g_string_new("");
    g_string_append_printf(code,
        "#include <gtk/gtk.h>\n"
        "#include <sqlite3.h>\n\n"
    );

    for (int i = 0; i < ide.control_count; i++) {
        FormControl *fc = &ide.controls[i];
        if (strlen(fc->signal_name) > 0 && strlen(fc->handler_name) > 0) {
            if (is_gboolean_signal(fc->signal_name)) {
                g_string_append_printf(code,
                    "static gboolean %s(GtkWidget *widget, gpointer event_or_data, gpointer user_data) {\n"
                    "    (void)widget; (void)event_or_data; (void)user_data;\n"
                    "    g_print(\"Evento [%%s] en %%s\\n\", \"%s\", \"%s\");\n"
                    "    return FALSE;\n"
                    "}\n\n",
                    fc->handler_name, fc->signal_name, fc->name);
            } else {
                g_string_append_printf(code,
                    "static void %s(GtkWidget *widget, gpointer user_data) {\n"
                    "    (void)widget; (void)user_data;\n"
                    "    g_print(\"Evento [%%s] en %%s\\n\", \"%s\", \"%s\");\n"
                    "}\n\n",
                    fc->handler_name, fc->signal_name, fc->name);
            }
        }
    }

    g_string_append_printf(code,
        "int main(int argc, char *argv[]) {\n"
        "    gtk_init(&argc, &argv);\n"
        "    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);\n"
        "    gtk_window_set_title(GTK_WINDOW(window), \"%s\");\n"
        "    gtk_window_set_default_size(GTK_WINDOW(window), %d, %d);\n"
        "    g_signal_connect(window, \"destroy\", G_CALLBACK(gtk_main_quit), NULL);\n\n"
        "    GtkWidget *fixed = gtk_fixed_new();\n"
        "    gtk_container_add(GTK_CONTAINER(window), fixed);\n\n",
        win_title, win_w, win_h
    );

    for (int i = 0; i < ide.control_count; i++) {
        FormControl *fc = &ide.controls[i];
        switch (fc->type) {
            case CTRL_BUTTON:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_button_new_with_label(\"%s\");\n", fc->name, fc->text);
                break;
            case CTRL_TOGGLEBUTTON:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_toggle_button_new_with_label(\"%s\");\n", fc->name, fc->text);
                break;
            case CTRL_LABEL:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_label_new(\"%s\");\n", fc->name, fc->text);
                break;
            case CTRL_ENTRY:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_entry_new();\n    gtk_entry_set_text(GTK_ENTRY(%s), \"%s\");\n", fc->name, fc->name, fc->text);
                break;
            case CTRL_SEARCHENTRY:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_search_entry_new();\n    gtk_entry_set_text(GTK_ENTRY(%s), \"%s\");\n", fc->name, fc->name, fc->text);
                break;
            case CTRL_TEXTVIEW:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_text_view_new();\n", fc->name);
                break;
            case CTRL_CHECKBUTTON:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_check_button_new_with_label(\"%s\");\n", fc->name, fc->text);
                break;
            case CTRL_RADIOBUTTON:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_radio_button_new_with_label(NULL, \"%s\");\n", fc->name, fc->text);
                break;
            case CTRL_COMBOBOX:
                g_string_append_printf(code,
                    "    GtkListStore *%s_store = gtk_list_store_new(1, G_TYPE_STRING);\n"
                    "    GtkTreeIter %s_iter;\n"
                    "    gtk_list_store_append(%s_store, &%s_iter);\n"
                    "    gtk_list_store_set(%s_store, &%s_iter, 0, \"%s\", -1);\n"
                    "    GtkWidget *%s = gtk_combo_box_new_with_model(GTK_TREE_MODEL(%s_store));\n"
                    "    g_object_unref(%s_store);\n"
                    "    GtkCellRenderer *%s_ren = gtk_cell_renderer_text_new();\n"
                    "    gtk_cell_layout_pack_start(GTK_CELL_LAYOUT(%s), %s_ren, TRUE);\n"
                    "    gtk_cell_layout_add_attribute(GTK_CELL_LAYOUT(%s), %s_ren, \"text\", 0);\n"
                    "    gtk_combo_box_set_active(GTK_COMBO_BOX(%s), 0);\n",
                    fc->name, fc->name, fc->name, fc->name, fc->name, fc->name,
                    fc->text, fc->name, fc->name, fc->name, fc->name, fc->name,
                    fc->name, fc->name, fc->name, fc->name);
                break;
            case CTRL_COMBOBOX_TEXT:
                g_string_append_printf(code,
                    "    GtkWidget *%s = gtk_combo_box_text_new();\n"
                    "    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(%s), \"%s\");\n"
                    "    gtk_combo_box_set_active(GTK_COMBO_BOX(%s), 0);\n",
                    fc->name, fc->name, fc->text, fc->name);
                break;
            case CTRL_SPINBUTTON:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_spin_button_new_with_range(0, 100, 1);\n", fc->name);
                break;
            case CTRL_PROGRESSBAR:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_progress_bar_new();\n    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(%s), 0.5);\n", fc->name, fc->name);
                break;
            case CTRL_LEVELBAR:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_level_bar_new_for_interval(0, 10);\n    gtk_level_bar_set_value(GTK_LEVEL_BAR(%s), 6);\n", fc->name, fc->name);
                break;
            case CTRL_SCALE:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);\n", fc->name);
                break;
            case CTRL_SWITCH:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_switch_new();\n", fc->name);
                break;
            case CTRL_IMAGE:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_image_new_from_icon_name(\"image-x-generic\", GTK_ICON_SIZE_DIALOG);\n", fc->name);
                break;
            case CTRL_SPINNER:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_spinner_new();\n    gtk_spinner_start(GTK_SPINNER(%s));\n", fc->name, fc->name);
                break;
            case CTRL_CALENDAR:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_calendar_new();\n", fc->name);
                break;
            case CTRL_TREEVIEW:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_tree_view_new();\n", fc->name);
                break;
            case CTRL_FRAME:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_frame_new(\"%s\");\n", fc->name, fc->text);
                break;
            case CTRL_SEPARATOR:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);\n", fc->name);
                break;
            case CTRL_LINKBUTTON:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_link_button_new_with_label(\"https://gtk.org\", \"%s\");\n", fc->name, fc->text);
                break;
            case CTRL_VOLUMEBUTTON:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_volume_button_new();\n", fc->name);
                break;
            case CTRL_COLORBUTTON:
                g_string_append_printf(code, "    GtkWidget *%s = gtk_color_button_new();\n", fc->name);
                break;
        }
        g_string_append_printf(code,
            "    gtk_widget_set_size_request(%s, %d, %d);\n"
            "    gtk_fixed_put(GTK_FIXED(fixed), %s, %d, %d);\n",
            fc->name, fc->width, fc->height, fc->name, fc->x, fc->y);

        if (strlen(fc->signal_name) > 0 && strlen(fc->handler_name) > 0) {
            g_string_append_printf(code,
                "    g_signal_connect(%s, \"%s\", G_CALLBACK(%s), NULL);\n",
                fc->name, fc->signal_name, fc->handler_name);
        }
        g_string_append(code, "\n");
    }

    g_string_append(code,
        "    gtk_widget_show_all(window);\n"
        "    gtk_main();\n"
        "    return 0;\n"
        "}\n"
    );

    gtk_text_buffer_set_text(ide.code_buffer, code->str, -1);
    g_string_free(code, TRUE);
}