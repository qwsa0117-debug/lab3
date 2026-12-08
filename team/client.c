#include "protocol.h"
#include "../net.h"
#include <glib-unix.h>
#include <gtk/gtk.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

typedef struct {
    int fd;
    gboolean joined;
    GtkWidget *window, *entry, *send, *file;
    GtkTextBuffer *log;
    GString *pending;
    const char *send_path;
    char *receive_dir;
} Client;

static void log_line(Client *client, const char *line)
{
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(client->log,&end);
    gtk_text_buffer_insert(client->log,&end,line,-1);
    gtk_text_buffer_insert(client->log,&end,"\n",1);
    g_print("%s\n",line);
}

static gboolean transmit(Client *client, const char *frame)
{
    if (send_all(client->fd,frame,strlen(frame)) == 0)
        return TRUE;
    log_line(client,"Could not send. The connection is closed.");
    return FALSE;
}

static gboolean send_text(Client *client, const char *body)
{
    if (!client->joined || !*body || strlen(body)>TEXT_MAX || strpbrk(body,"\r\n"))
        return FALSE;
    char *frame = g_strdup_printf("MSG %s\n",body);
    gboolean ok = transmit(client,frame);
    g_free(frame);
    if (ok) {
        char *log = g_strdup_printf("You: %s",body);
        log_line(client,log);
        g_free(log);
    }
    return ok;
}

static gboolean send_file(Client *client, const char *path)
{
    char *name = g_path_get_basename(path);
    char *contents = NULL;
    gsize n = 0;
    struct stat info;
    gboolean ok = FALSE;
    if (!client->joined || !valid_token(name, FILE_NAME_MAX, TRUE) ||
        stat(path,&info) || !S_ISREG(info.st_mode) || info.st_size > FILE_MAX ||
        !g_file_get_contents(path,&contents,&n,NULL) || n > FILE_MAX) {
        log_line(client,"Choose a regular file of up to 64 KiB with a simple filename.");
    } else {
        char *encoded = g_base64_encode((const guchar *)contents,n);
        char *frame = g_strdup_printf("FILE %s %s\n",name,encoded);
        ok = transmit(client,frame);
        if (ok) {
            char *line = g_strdup_printf("Sent %s (%zu bytes)",name,n);
            log_line(client,line);
            g_free(line);
        }
        g_free(frame);
        g_free(encoded);
    }
    g_free(contents);
    g_free(name);
    return ok;
}

static gboolean capture(gpointer data)
{
    Client *client = data;
    const char *target = g_getenv("LAB3_CAPTURE");
    if (!target)
        return G_SOURCE_REMOVE;
    GdkWindow *surface = gtk_widget_get_window(client->window);
    gdk_display_sync(gtk_widget_get_display(client->window));
    GdkPixbuf *image = gdk_pixbuf_get_from_window(surface,0,0,
        gtk_widget_get_allocated_width(client->window),
        gtk_widget_get_allocated_height(client->window));
    if (image) {
        GError *error = NULL;
        if (!gdk_pixbuf_save(image,target,"png",&error,NULL)) {
            g_printerr("%s\n",error->message);
            g_error_free(error);
        }
        g_object_unref(image);
    }
    return G_SOURCE_REMOVE;
}

static gboolean save_received(Client *client, const char *sender,
                              const char *name, const char *encoded)
{
    if (!valid_token(name,FILE_NAME_MAX,TRUE) || !valid_base64(encoded) ||
        g_mkdir_with_parents(client->receive_dir,0700) < 0)
        return FALSE;
    char *path = g_build_filename(client->receive_dir,name,NULL);
    gsize size;
    guchar *data = g_base64_decode(encoded,&size);
    int out = open(path,O_WRONLY|O_CREAT|O_EXCL,0600);
    gboolean ok = out >= 0;
    if (ok) {
        gsize saved = 0;
        while (saved < size) {
            ssize_t n = write(out,data+saved,size-saved);
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0)
                break;
            saved += (gsize)n;
        }
        int rc = close(out);
        ok = rc == 0 && saved == size;
        if (!ok)
            unlink(path);
    }
    if (ok) {
        char *line = g_strdup_printf("Received %s from %s (%zu bytes)",name,sender,size);
        log_line(client,line);
        g_free(line);
        if (g_getenv("LAB3_CAPTURE")) {
            gtk_window_present(GTK_WINDOW(client->window));
            gdk_window_raise(gtk_widget_get_window(client->window));
            g_timeout_add(200,capture,client);
        }
    }
    g_free(data);
    g_free(path);
    return ok;
}

static gboolean demo_send(gpointer data)
{
    Client *client = data;
    send_text(client,"Hello Bob, here is the Lab3 file.");
    send_file(client,client->send_path);
    return G_SOURCE_REMOVE;
}

static void accept_frame(Client *client, char *line)
{
    if (!g_utf8_validate(line,-1,NULL))
        return;
    if (!strcmp(line,"OK Joined room")) {
        client->joined = TRUE;
        gtk_widget_set_sensitive(client->send,TRUE);
        gtk_widget_set_sensitive(client->file,TRUE);
        log_line(client,line);
        if (client->send_path)
            g_timeout_add(350,demo_send,client);
    } else if (g_str_has_prefix(line,"MSG ")) {
        char *name = line+4, *text = strchr(name,' ');
        if (!text)
            return;
        *text++ = '\0';
        char *message = g_strdup_printf("%s: %s",name,text);
        log_line(client,message);
        g_free(message);
    } else if (g_str_has_prefix(line,"FILE ")) {
        char **part = g_strsplit(line+5," ",3);
        if (g_strv_length(part)!=3 || !save_received(client,part[0],part[1],part[2]))
            log_line(client,"Could not save file. Check the filename and receive folder.");
        g_strfreev(part);
    } else if (g_str_has_prefix(line,"ERR ")) {
        log_line(client,line);
    }
}

static gboolean socket_ready(gint fd,GIOCondition condition,gpointer data)
{
    Client *client = data;
    char bytes[4096];
    (void)condition;
    ssize_t n = recv(fd,bytes,sizeof bytes,MSG_DONTWAIT);
    if (n<0 && (errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK))
        return G_SOURCE_CONTINUE;
    if (n>0 && !memchr(bytes,'\0',(size_t)n)) {
        g_string_append_len(client->pending,bytes,n);
        for (;;) {
            char *nl = memchr(client->pending->str,'\n',client->pending->len);
            if (!nl && client->pending->len <= FRAME_MAX)
                return G_SOURCE_CONTINUE;
            if (!nl || (gsize)(nl-client->pending->str)>FRAME_MAX)
                break;
            gssize length = nl-client->pending->str;
            *nl = '\0';
            accept_frame(client,client->pending->str);
            g_string_erase(client->pending,0,length+1);
        }
    }
    client->joined = FALSE;
    gtk_widget_set_sensitive(client->send,FALSE);
    gtk_widget_set_sensitive(client->file,FALSE);
    log_line(client,"Disconnected.");
    return G_SOURCE_REMOVE;
}

static void on_send(GtkWidget *widget,gpointer data)
{
    (void)widget;
    Client *client = data;
    if (send_text(client,gtk_entry_get_text(GTK_ENTRY(client->entry))))
        gtk_entry_set_text(GTK_ENTRY(client->entry),"");
}

static void on_file(GtkButton *button,gpointer data)
{
    (void)button;
    Client *client = data;
    GtkWidget *dialog = gtk_file_chooser_dialog_new("Send a file",GTK_WINDOW(client->window),
        GTK_FILE_CHOOSER_ACTION_OPEN,"_Cancel",GTK_RESPONSE_CANCEL,
        "_Send",GTK_RESPONSE_ACCEPT,NULL);
    if (gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT) {
        char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        send_file(client,path);
        g_free(path);
    }
    gtk_widget_destroy(dialog);
}

int main(int argc,char **argv)
{
    if ((argc!=3 && argc!=5) || !valid_token(argv[1],LABEL_MAX,FALSE) ||
        !valid_token(argv[2],LABEL_MAX,FALSE)) {
        fprintf(stderr,"usage: %s USER ROOM [--send-demo FILE | --receive-dir DIRECTORY]\n",argv[0]);
        return 2;
    }
    Client client = {0};
    if (argc==5 && !strcmp(argv[3],"--send-demo"))
        client.send_path = argv[4];
    else if (argc==5 && strcmp(argv[3],"--receive-dir"))
        return 2;
    client.receive_dir = argc==5 && !strcmp(argv[3],"--receive-dir") ?
        g_strdup(argv[4]) : g_strdup_printf("received-%s",argv[1]);

    client.fd = connect_local(MESSENGER_PORT);
    struct timeval timeout = {2,0};
    if (client.fd<0 || setsockopt(client.fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout)) {
        perror("messenger connection");
        if (client.fd>=0)
            close(client.fd);
        g_free(client.receive_dir);
        return 1;
    }
    setvbuf(stdout,NULL,_IOLBF,0);
    gtk_init(NULL,NULL);
    client.pending = g_string_new(NULL);
    client.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    char *title = g_strdup_printf("Lab3 Messenger - %s in %s",argv[1],argv[2]);
    gtk_window_set_title(GTK_WINDOW(client.window),title);
    gtk_window_set_default_size(GTK_WINDOW(client.window),640,330);
    gtk_container_set_border_width(GTK_CONTAINER(client.window),12);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL,8);
    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL,NULL);
    GtkWidget *view = gtk_text_view_new();
    client.entry = gtk_entry_new();
    client.send = gtk_button_new_with_label("Send");
    client.file = gtk_button_new_with_label("Send File");
    gtk_entry_set_placeholder_text(GTK_ENTRY(client.entry),"Type a message");
    gtk_entry_set_max_length(GTK_ENTRY(client.entry),TEXT_MAX);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view),FALSE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view),8);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view),GTK_WRAP_WORD_CHAR);
    client.log = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
    gtk_container_add(GTK_CONTAINER(client.window),box);
    gtk_box_pack_start(GTK_BOX(box),gtk_label_new(title),FALSE,FALSE,0);
    gtk_container_add(GTK_CONTAINER(scroll),view);
    gtk_box_pack_start(GTK_BOX(box),scroll,TRUE,TRUE,0);
    gtk_box_pack_start(GTK_BOX(box),toolbar,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(toolbar),client.entry,TRUE,TRUE,0);
    gtk_box_pack_start(GTK_BOX(toolbar),client.send,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(toolbar),client.file,FALSE,FALSE,0);
    gtk_widget_set_sensitive(client.send,FALSE);
    gtk_widget_set_sensitive(client.file,FALSE);
    g_signal_connect(client.window,"destroy",G_CALLBACK(gtk_main_quit),NULL);
    g_signal_connect(client.entry,"activate",G_CALLBACK(on_send),&client);
    g_signal_connect(client.send,"clicked",G_CALLBACK(on_send),&client);
    g_signal_connect(client.file,"clicked",G_CALLBACK(on_file),&client);
    gtk_widget_show_all(client.window);
    g_free(title);
    char *join = g_strdup_printf("JOIN %s %s\n",argv[2],argv[1]);
    gboolean sent = transmit(&client,join);
    g_free(join);
    if (sent) {
        g_unix_fd_add(client.fd,G_IO_IN|G_IO_HUP|G_IO_ERR,socket_ready,&client);
        gtk_main();
    }
    close(client.fd);
    g_string_free(client.pending,TRUE);
    g_free(client.receive_dir);
    return !sent;
}
