#include <gtk/gtk.h>
#include <sqlite3.h>

static void on_btn_2_clicked(GtkWidget *widget, gpointer user_data) {
    (void)widget; (void)user_data;
    g_print("Evento [%s] en %s\n", "clicked", "btn_2");
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), "Welcome");
    gtk_window_set_default_size(GTK_WINDOW(window), 640, 480);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *fixed = gtk_fixed_new();
    gtk_container_add(GTK_CONTAINER(window), fixed);

    GtkWidget *lbl_1 = gtk_label_new("Visual C GTK3 v1.87");
    gtk_widget_set_size_request(lbl_1, 150, 36);
    gtk_fixed_put(GTK_FIXED(fixed), lbl_1, 225, 111);

    GtkWidget *btn_2 = gtk_button_new_with_label("Salir");
    gtk_widget_set_size_request(btn_2, 150, 36);
    gtk_fixed_put(GTK_FIXED(fixed), btn_2, 225, 177);
    g_signal_connect(btn_2, "clicked", G_CALLBACK(gtk_main_quit), NULL);

    gtk_widget_show_all(window);
    gtk_main();
    return 0;
}
