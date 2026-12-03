#include "core.hpp"
#include <gtk/gtk.h>
#include <cstdlib>
#include <sys/stat.h>

namespace {
constexpr const char* language_names[] = {"Detect automatically", "English", "Indonesian", "Japanese", "German", "Norwegian Bokmal", "Norwegian Nynorsk", "Chinese (Simplified)", "Korean", "Arabic", "French", "Spanish", nullptr};
constexpr const char* language_codes[] = {"auto", "en", "id", "ja", "de", "nb", "nn", "zh-Hans", "ko", "ar", "fr", "es"};
constexpr const char* modes[] = {"NMT only", "LLM only", "Hybrid", nullptr};
constexpr unsigned language_count = sizeof(language_codes) / sizeof(language_codes[0]);
struct Ui {
    GtkTextBuffer* source{};
    GtkTextBuffer* output{};
    GtkDropDown* from{};
    GtkDropDown* to{};
    GtkDropDown* mode{};
    GtkLabel* status{};
    uft::Controller controller;
};
std::string read(GtkTextBuffer* buffer) {
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    auto* value = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    std::string result(value ? value : "");
    g_free(value);
    return result;
}
void translate(GtkButton*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    const auto from = gtk_drop_down_get_selected(u.from);
    const auto to = gtk_drop_down_get_selected(u.to);
    const auto mode = gtk_drop_down_get_selected(u.mode);
    if (from >= language_count || to >= language_count - 1 || mode > 2) {
        gtk_label_set_text(u.status, "Select languages and mode.");
        return;
    }
    uft::Request request;
    request.text = read(u.source);
    request.source = language_codes[from];
    request.target = language_codes[to + 1];
    request.mode = static_cast<uft::Mode>(mode);
    // No inference engine exists in this milestone. This synchronous call only
    // validates the request and returns the missing-engine error. Wire Worker
    // to the main context before enabling a real backend.
    auto result = u.controller.translate(request);
    gtk_text_buffer_set_text(u.output, result.text.c_str(), -1);
    gtk_label_set_text(u.status, result.error.empty() ? "Translation complete." : result.error.c_str());
}
void clear(GtkButton*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    gtk_text_buffer_set_text(u.source, "", -1);
    gtk_text_buffer_set_text(u.output, "", -1);
    gtk_label_set_text(u.status, "Ready. Translation engines not installed.");
}
void swap(GtkButton*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    const auto from = gtk_drop_down_get_selected(u.from);
    const auto to = gtk_drop_down_get_selected(u.to);
    if (from == 0 || from >= language_count || to >= language_count - 1) {
        gtk_label_set_text(u.status, "Choose an explicit source language before swapping.");
        return;
    }
    gtk_drop_down_set_selected(u.from, to + 1);
    gtk_drop_down_set_selected(u.to, from - 1);
    auto previous = read(u.output);
    if (!previous.empty()) gtk_text_buffer_set_text(u.source, previous.c_str(), -1);
    gtk_text_buffer_set_text(u.output, "", -1);
    gtk_label_set_text(u.status, "Languages swapped.");
}
void copy(GtkButton* button, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    auto value = read(u.output);
    if (value.empty()) return;
    gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(button)), value.c_str());
    gtk_label_set_text(u.status, "Copied translation.");
}
GtkWidget* panel(const char* label, GtkTextBuffer** buffer, bool editable) {
    auto* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    auto* heading = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(heading), 0);
    gtk_box_append(GTK_BOX(box), heading);
    auto* scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_widget_set_hexpand(box, TRUE);
    auto* view = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view), editable);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(view), editable);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view), 10);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(view), 10);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(view), 10);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(view), 10);
    *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), view);
    gtk_box_append(GTK_BOX(box), scroll);
    return box;
}
void button(GtkWidget* box, const char* label, GCallback callback, Ui* u) {
    auto* b = gtk_button_new_with_label(label);
    if (callback) g_signal_connect(b, "clicked", callback, u);
    else gtk_widget_set_sensitive(b, FALSE);
    gtk_box_append(GTK_BOX(box), b);
}
void activate(GtkApplication* app, gpointer) {
    if (auto* settings = gtk_settings_get_default())
        g_object_set(settings, "gtk-enable-animations", FALSE, "gtk-cursor-blink", FALSE, nullptr);
    auto* window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "UndefinedFantasticTranslation");
    gtk_window_set_default_size(GTK_WINDOW(window), 1100, 650);
    auto* u = new Ui;
    g_object_set_data_full(G_OBJECT(window), "uft-ui", u, [](gpointer p) { delete static_cast<Ui*>(p); });
    auto* layout = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(layout, 16); gtk_widget_set_margin_end(layout, 16);
    gtk_widget_set_margin_top(layout, 16); gtk_widget_set_margin_bottom(layout, 16);
    gtk_window_set_child(GTK_WINDOW(window), layout);
    auto* title = gtk_label_new("Offline translation — foundation build");
    gtk_label_set_xalign(GTK_LABEL(title), 0);
    gtk_box_append(GTK_BOX(layout), title);
    auto* controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_append(GTK_BOX(layout), controls);
    gtk_box_append(GTK_BOX(controls), gtk_label_new("From"));
    u->from = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(language_names));
    gtk_box_append(GTK_BOX(controls), GTK_WIDGET(u->from));
    button(controls, "Swap", G_CALLBACK(swap), u);
    gtk_box_append(GTK_BOX(controls), gtk_label_new("To"));
    u->to = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(language_names + 1));
    gtk_box_append(GTK_BOX(controls), GTK_WIDGET(u->to));
    gtk_box_append(GTK_BOX(controls), gtk_label_new("Mode"));
    u->mode = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(modes));
    gtk_box_append(GTK_BOX(controls), GTK_WIDGET(u->mode));
    auto* panes = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_set_homogeneous(GTK_BOX(panes), TRUE);
    gtk_widget_set_vexpand(panes, TRUE);
    gtk_box_append(GTK_BOX(panes), panel("Source text", &u->source, true));
    gtk_box_append(GTK_BOX(panes), panel("Translation", &u->output, false));
    gtk_box_append(GTK_BOX(layout), panes);
    auto* actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    button(actions, "Translate", G_CALLBACK(translate), u);
    button(actions, "Cancel", nullptr, u);
    button(actions, "Clear", G_CALLBACK(clear), u);
    button(actions, "Copy translation", G_CALLBACK(copy), u);
    gtk_box_append(GTK_BOX(layout), actions);
    u->status = GTK_LABEL(gtk_label_new("Ready. Translation engines not installed."));
    gtk_label_set_xalign(u->status, 0);
    gtk_label_set_wrap(u->status, TRUE);
    gtk_box_append(GTK_BOX(layout), GTK_WIDGET(u->status));
    gtk_window_present(GTK_WINDOW(window));
}
}
int main(int argc, char** argv) {
    ::umask(0077);
    const char* home = std::getenv("HOME");
    if (!home) return EXIT_FAILURE;
    try {
        uft::Storage storage(home);
        storage.redirect_caches();
    } catch (...) { return EXIT_FAILURE; } // Fail closed, before initializing toolkit caches.
    gdk_set_allowed_backends("wayland");
    auto* app = gtk_application_new("io.github.GraderGamer2.UndefinedFantasticTranslation", G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(activate), nullptr);
    const int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
