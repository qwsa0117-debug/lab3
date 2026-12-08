#include <gtk/gtk.h>
#include <string.h>

typedef struct {
    GtkWidget *window, *status;
    GtkTextBuffer *buffer;
    char *path;
} Editor;

static void show_status(Editor *e, const char *action)
{
    char *text = g_strdup_printf("%s  %s", action, e->path ? e->path : "Untitled");
    gtk_label_set_text(GTK_LABEL(e->status), text);
    g_free(text);
}

static void show_error(Editor *e, const char *message)
{
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(e->window),
        GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "%s", message);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

static gboolean load_file(Editor *e, const char *path)
{
    char *text;
    GError *error = NULL;
    gsize n;
    if (!g_file_get_contents(path, &text, &n, &error)) {
        show_error(e, error->message);
        g_error_free(error);
        return FALSE;
    }
    if (n > G_MAXINT || !g_utf8_validate(text, (gssize)n, NULL)) {
        show_error(e, "The file must contain valid UTF-8 text.");
        g_free(text);
        return FALSE;
    }
    gtk_text_buffer_set_text(e->buffer, text, (gint)n);
    gtk_text_buffer_set_modified(e->buffer, FALSE);
    g_free(text);
    char *copy = g_strdup(path);
    g_free(e->path);
    e->path = copy;
    show_status(e, "Opened");
    return TRUE;
}

static gboolean save_file(Editor *e, const char *path)
{
    GtkTextIter start, end;
    GError *error = NULL;
    gtk_text_buffer_get_bounds(e->buffer, &start, &end);
    char *text = gtk_text_buffer_get_text(e->buffer, &start, &end, FALSE);
    gboolean saved = g_file_set_contents(path, text, -1, &error);
    g_free(text);
    if (!saved) {
        show_error(e, error->message);
        g_error_free(error);
        return FALSE;
    }
    char *copy = g_strdup(path);
    g_free(e->path);
    e->path = copy;
    gtk_text_buffer_set_modified(e->buffer, FALSE);
    show_status(e, "Saved");
    return TRUE;
}

static char *choose_file(Editor *e, gboolean save)
{
    GtkWidget *dialog = gtk_file_chooser_dialog_new(save ? "Save As" : "Open",
        GTK_WINDOW(e->window), save ? GTK_FILE_CHOOSER_ACTION_SAVE
                                    : GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel", GTK_RESPONSE_CANCEL, save ? "_Save" : "_Open",
        GTK_RESPONSE_ACCEPT, NULL);
    if (save) {
        gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog), TRUE);
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "notes.txt");
    }
    char *path = NULL;
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT)
        path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
    gtk_widget_destroy(dialog);
    return path;
}

static gboolean may_discard(Editor *e)
{
    if (!gtk_text_buffer_get_modified(e->buffer))
        return TRUE;
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(e->window),
        GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
        "%s", "Discard unsaved changes?");
    int response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    return response == GTK_RESPONSE_YES;
}

static gboolean on_close(GtkWidget *widget, GdkEvent *event, gpointer data)
{
    (void)widget;
    (void)event;
    return !may_discard(data);
}

static void on_open(GtkButton *button, gpointer data)
{
    (void)button;
    Editor *e = data;
    if (!may_discard(e))
        return;
    char *path = choose_file(e, FALSE);
    if (path)
        load_file(e, path);
    g_free(path);
}

static void on_save_as(GtkButton *button, gpointer data)
{
    (void)button;
    Editor *e = data;
    char *path = choose_file(e, TRUE);
    if (path)
        save_file(e, path);
    g_free(path);
}

static void on_save(GtkButton *button, gpointer data)
{
    Editor *e = data;
    if (e->path)
        save_file(e, e->path);
    else
        on_save_as(button, data);
}

static gboolean capture(gpointer data)
{
    GtkWidget *window = GTK_WIDGET(data);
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
    return G_SOURCE_REMOVE;
}

static gboolean demo(gpointer data)
{
    Editor *e = data;
    if (load_file(e, "sample.txt")) {
        GtkTextIter end;
        gtk_text_buffer_get_end_iter(e->buffer, &end);
        gtk_text_buffer_insert(e->buffer, &end, "Edited in Lab3 GTK editor.\n", -1);
        if (save_file(e, "edited.txt")) {
            g_print("Opened sample.txt, appended text, saved edited.txt\n");
            g_timeout_add(250, capture, e->window);
        }
    }
    return G_SOURCE_REMOVE;
}

int main(int argc, char **argv)
{
    gboolean automatic = argc == 2 && !strcmp(argv[1], "--demo");
    if (automatic)
        argc = 1;
    gtk_init(&argc, &argv);

    Editor e = {0};
    e.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(e.window), "Lab3 GTK File Editor");
    gtk_window_set_default_size(GTK_WINDOW(e.window), 600, 330);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *open = gtk_button_new_with_label("Open");
    GtkWidget *save = gtk_button_new_with_label("Save");
    GtkWidget *save_as = gtk_button_new_with_label("Save As");
    GtkWidget *scroller = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *view = gtk_text_view_new();
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(view), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view), 8);
    e.buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
    e.status = gtk_label_new("Untitled");
    gtk_label_set_xalign(GTK_LABEL(e.status), 0.0f);
    gtk_container_set_border_width(GTK_CONTAINER(e.window), 12);
    gtk_container_add(GTK_CONTAINER(e.window), box);
    gtk_box_pack_start(GTK_BOX(box), toolbar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), open, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), save, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), save_as, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(scroller), view);
    gtk_box_pack_start(GTK_BOX(box), scroller, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), e.status, FALSE, FALSE, 0);
    g_signal_connect(e.window, "delete-event", G_CALLBACK(on_close), &e);
    g_signal_connect(e.window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(open, "clicked", G_CALLBACK(on_open), &e);
    g_signal_connect(save, "clicked", G_CALLBACK(on_save), &e);
    g_signal_connect(save_as, "clicked", G_CALLBACK(on_save_as), &e);
    gtk_widget_show_all(e.window);
    if (automatic)
        g_timeout_add(300, demo, &e);
    else if (argc == 2)
        load_file(&e, argv[1]);
    gtk_main();
    g_free(e.path);
    return 0;
}
