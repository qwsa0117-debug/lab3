#include <gtk/gtk.h>
#include <string.h>

static int automatic;

static void on_click(GtkButton *button, gpointer data)
{
    (void)button;
    gtk_label_set_text(GTK_LABEL(data), "Button clicked");
    g_print("GTK clicked signal received\n");
}

static void capture(GtkWidget *window)
{
    const char *path = g_getenv("LAB3_CAPTURE");
    if (path) {
        GdkWindow *surface = gtk_widget_get_window(window);
        gdk_display_sync(gtk_widget_get_display(window));
        GdkPixbuf *image = gdk_pixbuf_get_from_window(surface, 0, 0,
            gtk_widget_get_allocated_width(window),
            gtk_widget_get_allocated_height(window));
        if (image) {
            GError *error = NULL;
            if (!gdk_pixbuf_save(image, path, "png", &error, NULL)) {
                g_printerr("%s\n", error->message);
                g_error_free(error);
            }
            g_object_unref(image);
        }
    }
}

static gboolean demo(gpointer data)
{
    gtk_button_clicked(GTK_BUTTON(data));
    while (gtk_events_pending()) gtk_main_iteration();
    capture(gtk_widget_get_toplevel(GTK_WIDGET(data)));
    return G_SOURCE_REMOVE;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--demo")) {
        automatic = 1;
        argc = 1;
    }
    gtk_init(&argc, &argv);
    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *label = gtk_label_new("Waiting for a click");
    GtkWidget *button = gtk_button_new_with_label("Click me");
    gtk_window_set_title(GTK_WINDOW(window), "Lab3 GTK Demo");
    gtk_window_set_default_size(GTK_WINDOW(window), 440, 170);
    gtk_container_set_border_width(GTK_CONTAINER(window), 18);
    gtk_container_add(GTK_CONTAINER(window), box);
    gtk_box_pack_start(GTK_BOX(box), label, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(button, "clicked", G_CALLBACK(on_click), label);
    gtk_widget_show_all(window);
    if (automatic)
        g_timeout_add(300, demo, button);
    gtk_main();
    return 0;
}
