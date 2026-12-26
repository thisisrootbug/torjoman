#include <gtk/gtk.h>
#include "translator.h"

typedef struct {
    GtkApplication *app;
    Translator *translator;
    GCancellable *cancel;
    GtkTextBuffer *input, *output;
    GtkWidget *translate, *copy, *status;
} Ui;

static char *buffer_text(GtkTextBuffer *b)
{
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(b, &start, &end);
    return gtk_text_buffer_get_text(b, &start, &end, FALSE);
}

static void set_status(Ui *ui, const char *text)
{
    gtk_label_set_text(GTK_LABEL(ui->status), text);
}

static void worker(GTask *task, gpointer source, gpointer text,
                   GCancellable *cancel)
{
    (void)source;
    Ui *ui = g_object_get_data(G_OBJECT(task), "ui");
    GError *error = NULL;
    char *result = translator_translate(ui->translator, text, cancel, &error);
    if (result)
        g_task_return_pointer(task, result, g_free);
    else
        g_task_return_error(task, error);
}

static void done(GObject *source, GAsyncResult *res, gpointer data)
{
    (void)source;
    Ui *ui = data;
    g_autoptr(GError) error = NULL;
    g_autofree char *arabic = g_task_propagate_pointer(G_TASK(res), &error);

    /* If cancelled, the window is gone: do not touch any widget. */
    if (!g_cancellable_is_cancelled(ui->cancel)) {
        gtk_widget_set_sensitive(ui->translate, TRUE);
        if (arabic) {
            gtk_text_buffer_set_text(ui->output, arabic, -1);
            gtk_widget_set_sensitive(ui->copy, TRUE);
            set_status(ui, "Translated");
        } else {
            set_status(ui, error->message);
        }
    }
    g_application_release(G_APPLICATION(ui->app));
}

static void on_translate(GtkButton *button, Ui *ui)
{
    (void)button;
    char *text = buffer_text(ui->input);
    g_autofree char *trimmed = g_strstrip(g_strdup(text));
    if (!*trimmed) {
        set_status(ui, "Type some English text first.");
        g_free(text);
        return;
    }
    gtk_widget_set_sensitive(ui->translate, FALSE);
    gtk_widget_set_sensitive(ui->copy, FALSE);
    gtk_text_buffer_set_text(ui->output, "", -1);
    set_status(ui, "Translating… (the first time also loads the model)");

    g_application_hold(G_APPLICATION(ui->app));
    GTask *task = g_task_new(NULL, ui->cancel, done, ui);
    g_object_set_data(G_OBJECT(task), "ui", ui);
    g_task_set_task_data(task, text, g_free);
    g_task_run_in_thread(task, worker);
    g_object_unref(task);
}

static void on_copy(GtkButton *button, Ui *ui)
{
    g_autofree char *text = buffer_text(ui->output);
    gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(button)), text);
    set_status(ui, "Copied");
}

static void on_destroy(GtkWidget *window, Ui *ui)
{
    (void)window;
    g_cancellable_cancel(ui->cancel);
}

static GtkWidget *add_text_area(GtkWidget *box, const char *title,
                                GtkTextBuffer **buffer)
{
    GtkWidget *label = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    GtkWidget *view = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view), 8);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(view), 8);
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), view);
    gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(scroll), TRUE);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(box), label);
    gtk_box_append(GTK_BOX(box), scroll);
    *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
    return view;
}

static void activate(GtkApplication *app, Ui *ui)
{
    GtkWindow *active = gtk_application_get_active_window(app);
    if (active) {
        gtk_window_present(active);
        return;
    }
    GtkWidget *window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "ترجمان");
    gtk_window_set_default_size(GTK_WINDOW(window), 640, 560);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(box, 12);
    gtk_widget_set_margin_bottom(box, 12);
    gtk_widget_set_margin_start(box, 12);
    gtk_widget_set_margin_end(box, 12);
    gtk_window_set_child(GTK_WINDOW(window), box);

    add_text_area(box, "English", &ui->input);
    ui->translate = gtk_button_new_with_label("ترجمة");
    gtk_widget_add_css_class(ui->translate, "suggested-action");
    gtk_box_append(GTK_BOX(box), ui->translate);

    GtkWidget *out = add_text_area(box, "عربي", &ui->output);
    gtk_widget_set_direction(out, GTK_TEXT_DIR_RTL);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(out), FALSE);
    pango_context_set_language(gtk_widget_get_pango_context(out),
                               pango_language_from_string("ar"));

    ui->copy = gtk_button_new_with_label("نسخ الترجمة");
    gtk_widget_set_sensitive(ui->copy, FALSE);
    gtk_box_append(GTK_BOX(box), ui->copy);
    ui->status = gtk_label_new("جاهز للترجمة");
    gtk_label_set_xalign(GTK_LABEL(ui->status), 0);
    gtk_label_set_wrap(GTK_LABEL(ui->status), TRUE);
    gtk_box_append(GTK_BOX(box), ui->status);

    g_signal_connect(ui->translate, "clicked", G_CALLBACK(on_translate), ui);
    g_signal_connect(ui->copy, "clicked", G_CALLBACK(on_copy), ui);
    g_signal_connect(window, "destroy", G_CALLBACK(on_destroy), ui);
    gtk_window_present(GTK_WINDOW(window));
}

int main(int argc, char **argv)
{
    Ui ui = {0};
    ui.app = gtk_application_new("org.torjoman.App", G_APPLICATION_NON_UNIQUE);
    ui.translator = translator_new();
    ui.cancel = g_cancellable_new();
    g_signal_connect(ui.app, "activate", G_CALLBACK(activate), &ui);
    int status = g_application_run(G_APPLICATION(ui.app), argc, argv);
    translator_free(ui.translator);
    g_object_unref(ui.cancel);
    g_object_unref(ui.app);
    return status;
}
