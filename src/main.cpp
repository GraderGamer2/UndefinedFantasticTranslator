#include "core.hpp"
#ifdef UFT_HAVE_NMT
#include "nmt.hpp"
#endif
#ifdef UFT_HAVE_LLM
#include "llm.hpp"
#include "llm_registry.hpp"
#endif
#include <memory>
#include <gtk/gtk.h>
#include <cstdlib>
#include <sys/stat.h>

namespace {
constexpr const char* language_names[] = {"Auto detection (pending)", "English", "Indonesian", "Japanese", "German", "Norwegian Bokmal", "Norwegian Nynorsk", "Chinese (Simplified)", "Korean", "Arabic", "French", "Spanish", nullptr};
constexpr const char* language_codes[] = {"auto", "en", "id", "ja", "de", "nb", "nn", "zh-Hans", "ko", "ar", "fr", "es"};
#ifdef UFT_HAVE_LLM
constexpr const char* modes[] = {"NMT only", "LLM only (preview)", "Hybrid (pending)", nullptr};
constexpr const char* quants[] = {"Q4_K_M", "Q6_K", "Q8_0", nullptr};
#else
constexpr const char* modes[] = {"NMT only", "LLM only (pending)", "Hybrid (pending)", nullptr};
#endif
constexpr unsigned language_count = sizeof(language_codes) / sizeof(language_codes[0]);
struct Ui {
    GtkTextBuffer* source{};
    GtkTextBuffer* output{};
    GtkDropDown* from{};
    GtkDropDown* to{};
    GtkDropDown* mode{};
    GtkLabel* status{};
    GtkWindow* window{};
    GtkWidget* translate_button{};
    GtkWidget* cancel_button{};
    GtkWidget* controls{};
    GtkWidget* source_view{};
    GtkWidget* clear_button{};
    GtkSpinButton* cpu_threads{};
    GtkCheckButton* retain_model{};
    bool busy = false;
    bool closing = false;
    bool cancel_requested = false;
    GtkDropDown* quant{};
    GtkSpinButton* gpu_layers{};
    std::unique_ptr<uft::Engine> engine;
    std::unique_ptr<uft::Engine> llm;
    uft::Controller controller;
    uft::Worker worker;
    explicit Ui(const std::filesystem::path& root)
      : engine(
#ifdef UFT_HAVE_NMT
          std::make_unique<uft::NllbEngine>(root / "Models/NMT/nllb-200-distilled-600M-ct2-int8")
#else
          nullptr
#endif
        ), llm(
#ifdef UFT_HAVE_LLM
          std::make_unique<uft::HyMtEngine>(root / "Models/LLM")
#else
          nullptr
#endif
        ), controller(engine.get(), llm.get()), worker(controller) { (void)root; }
};
void busy_state(Ui& u, bool busy) {
    u.busy = busy;
    gtk_widget_set_sensitive(u.translate_button, !busy);
    gtk_widget_set_sensitive(u.cancel_button, busy);
    gtk_widget_set_sensitive(u.controls, !busy);
    gtk_widget_set_sensitive(u.clear_button, !busy);
    gtk_widget_set_sensitive(u.source_view, !busy);
}
struct Delivery {
    GWeakRef window;
    uft::Result result;
    explicit Delivery(GtkWindow* w) { g_weak_ref_init(&window, G_OBJECT(w)); }
    ~Delivery() { g_weak_ref_clear(&window); }
};
gboolean deliver(gpointer data) {
    auto& d = *static_cast<Delivery*>(data);
    auto* window = g_weak_ref_get(&d.window);
    if (!window) return G_SOURCE_REMOVE;
    auto* u = static_cast<Ui*>(g_object_get_data(G_OBJECT(window), "uft-ui"));
    if (u) {
        busy_state(*u, false);
        if (u->closing) gtk_window_destroy(GTK_WINDOW(window));
        else if (u->cancel_requested || d.result.cancelled) gtk_label_set_text(u->status, "Cancelled.");
        else if (!d.result.error.empty()) gtk_label_set_text(u->status, d.result.error.c_str());
        else {
            gtk_text_buffer_set_text(u->output, d.result.text.c_str(), -1);
            gtk_label_set_text(u->status, "Translation complete. Experimental model; review accuracy.");
        }
    }
    g_object_unref(window);
    return G_SOURCE_REMOVE;
}
void cancel(GtkButton*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    if (!u.busy) return;
    u.cancel_requested = true;
    u.worker.cancel();
    gtk_widget_set_sensitive(u.cancel_button, FALSE);
    gtk_label_set_text(u.status, "Cancelling after the current model operation...");
}
gboolean close_request(GtkWindow*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    if (!u.busy) return FALSE;
    u.closing = true;
    cancel(nullptr, &u);
    return TRUE;
}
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
    request.resources.cpu_threads = static_cast<unsigned>(gtk_spin_button_get_value_as_int(u.cpu_threads));
    request.resources.retain_model = gtk_check_button_get_active(u.retain_model);
#ifdef UFT_HAVE_LLM
    if (request.mode == uft::Mode::llm) {
        const auto index = gtk_drop_down_get_selected(u.quant);
        if (index >= uft::hymt::models.size()) {
            gtk_label_set_text(u.status, "Select a registered GGUF quantization.");
            return;
        }
        request.resources.llm_quant = uft::hymt::models[index].quant;
        request.resources.gpu_layers = gtk_spin_button_get_value_as_int(u.gpu_layers);
    }
#endif
    if (u.busy) return;
    u.cancel_requested = false;
    // The shared delivery owns only a weak GObject reference. Main-context
    // dispatch never accesses a destroyed window and never performs inference.
    auto delivery = std::make_shared<Delivery>(u.window);
    if (!u.worker.submit(std::move(request), [delivery](uft::Result result) {
        delivery->result = std::move(result);
        auto* handle = new std::shared_ptr<Delivery>(delivery);
        g_idle_add_full(G_PRIORITY_DEFAULT, [](gpointer p) -> gboolean {
            return deliver(static_cast<std::shared_ptr<Delivery>*>(p)->get());
        }, handle, [](gpointer p) { delete static_cast<std::shared_ptr<Delivery>*>(p); });
    })) {
        gtk_label_set_text(u.status, "A translation is already running.");
        return;
    }
    gtk_text_buffer_set_text(u.output, "", -1);
    busy_state(u, true);
    gtk_label_set_text(u.status, "Translating / loading model...");
}
void clear(GtkButton*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    gtk_text_buffer_set_text(u.source, "", -1);
    gtk_text_buffer_set_text(u.output, "", -1);
    gtk_label_set_text(u.status, "Ready. Install the selected translation model as described in README.");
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
GtkWidget* panel(const char* label, GtkTextBuffer** buffer, bool editable, GtkWidget** view_out = nullptr) {
    auto* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    auto* heading = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(heading), 0);
    gtk_box_append(GTK_BOX(box), heading);
    auto* scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_widget_set_hexpand(box, TRUE);
    auto* view = gtk_text_view_new();
    if (view_out) *view_out = view;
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
GtkWidget* button(GtkWidget* box, const char* label, GCallback callback, Ui* u) {
    auto* b = gtk_button_new_with_label(label);
    if (callback) g_signal_connect(b, "clicked", callback, u);
    else gtk_widget_set_sensitive(b, FALSE);
    gtk_box_append(GTK_BOX(box), b);
    return b;
}
void activate(GtkApplication* app, gpointer data) {
    if (auto* settings = gtk_settings_get_default())
        g_object_set(settings, "gtk-enable-animations", FALSE, "gtk-cursor-blink", FALSE, nullptr);
    auto* window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "UndefinedFantasticTranslation");
    gtk_window_set_default_size(GTK_WINDOW(window), 1100, 650);
    auto* u = new Ui(*static_cast<const std::filesystem::path*>(data));
    u->window = GTK_WINDOW(window);
    g_signal_connect(window, "close-request", G_CALLBACK(close_request), u);
    g_object_set_data_full(G_OBJECT(window), "uft-ui", u, [](gpointer p) { delete static_cast<Ui*>(p); });
    auto* layout = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(layout, 16); gtk_widget_set_margin_end(layout, 16);
    gtk_widget_set_margin_top(layout, 16); gtk_widget_set_margin_bottom(layout, 16);
    gtk_window_set_child(GTK_WINDOW(window), layout);
    auto* title = gtk_label_new("Offline translation — engine preview");
    gtk_label_set_xalign(GTK_LABEL(title), 0);
    gtk_box_append(GTK_BOX(layout), title);
    auto* controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    auto* controls_group = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    u->controls = controls_group;
    gtk_box_append(GTK_BOX(layout), controls_group);
    gtk_box_append(GTK_BOX(controls_group), controls);
    gtk_box_append(GTK_BOX(controls), gtk_label_new("From"));
    u->from = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(language_names));
    gtk_box_append(GTK_BOX(controls), GTK_WIDGET(u->from));
    gtk_drop_down_set_selected(u->from, 1);
    button(controls, "Swap", G_CALLBACK(swap), u);
    gtk_box_append(GTK_BOX(controls), gtk_label_new("To"));
    u->to = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(language_names + 1));
    gtk_box_append(GTK_BOX(controls), GTK_WIDGET(u->to));
    gtk_drop_down_set_selected(u->to, 1);
    gtk_box_append(GTK_BOX(controls), gtk_label_new("Mode"));
    u->mode = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(modes));
    gtk_box_append(GTK_BOX(controls), GTK_WIDGET(u->mode));
    gtk_box_append(GTK_BOX(controls), gtk_label_new("CPU threads"));
    u->cpu_threads = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(1, 16, 1));
    gtk_spin_button_set_value(u->cpu_threads, 8);
    gtk_spin_button_set_numeric(u->cpu_threads, TRUE);
    gtk_widget_set_tooltip_text(GTK_WIDGET(u->cpu_threads), "Number of CPU inference threads (changes take effect on the next translation).");
    gtk_box_append(GTK_BOX(controls), GTK_WIDGET(u->cpu_threads));
    u->retain_model = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("Keep model loaded"));
    gtk_check_button_set_active(u->retain_model, TRUE);
    gtk_widget_set_tooltip_text(GTK_WIDGET(u->retain_model), "Uncheck to unload the model when the next translation finishes, reducing idle memory usage.");
    gtk_box_append(GTK_BOX(controls), GTK_WIDGET(u->retain_model));
#ifdef UFT_HAVE_LLM
    auto* llm_controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_append(GTK_BOX(controls_group), llm_controls);
    gtk_box_append(GTK_BOX(llm_controls), gtk_label_new("HY-MT GGUF"));
    u->quant = GTK_DROP_DOWN(gtk_drop_down_new_from_strings(quants));
    gtk_box_append(GTK_BOX(llm_controls), GTK_WIDGET(u->quant));
    gtk_box_append(GTK_BOX(llm_controls), gtk_label_new("GPU layers (LLM)"));
    u->gpu_layers = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(0, 16, 1));
    gtk_spin_button_set_numeric(u->gpu_layers, TRUE);
    gtk_widget_set_tooltip_text(GTK_WIDGET(u->gpu_layers), "0 = CPU (default). Vulkan0 offload is experimental; increase cautiously.");
    gtk_box_append(GTK_BOX(llm_controls), GTK_WIDGET(u->gpu_layers));
    gtk_box_append(GTK_BOX(llm_controls), gtk_label_new("HY-MT: territorial license; see README"));
    g_signal_connect(u->mode, "notify::selected", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer p) {
        auto* state = static_cast<Ui*>(p);
        const bool llm_mode = gtk_drop_down_get_selected(state->mode) == 1;
        gtk_widget_set_sensitive(GTK_WIDGET(state->quant), llm_mode);
        gtk_widget_set_sensitive(GTK_WIDGET(state->gpu_layers), llm_mode);
    }), u);
    gtk_widget_set_sensitive(GTK_WIDGET(u->quant), FALSE);
    gtk_widget_set_sensitive(GTK_WIDGET(u->gpu_layers), FALSE);
#endif
    auto* panes = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_set_homogeneous(GTK_BOX(panes), TRUE);
    gtk_widget_set_vexpand(panes, TRUE);
    gtk_box_append(GTK_BOX(panes), panel("Source text", &u->source, true, &u->source_view));
    gtk_box_append(GTK_BOX(panes), panel("Translation", &u->output, false));
    gtk_box_append(GTK_BOX(layout), panes);
    auto* actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    u->translate_button = button(actions, "Translate", G_CALLBACK(translate), u);
    u->cancel_button = button(actions, "Cancel", G_CALLBACK(cancel), u);
    gtk_widget_set_sensitive(u->cancel_button, FALSE);
    u->clear_button = button(actions, "Clear", G_CALLBACK(clear), u);
    button(actions, "Copy translation", G_CALLBACK(copy), u);
    gtk_box_append(GTK_BOX(layout), actions);
    u->status = GTK_LABEL(gtk_label_new("Ready. Install the selected translation model as described in README."));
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
    std::filesystem::path root;
    try {
        uft::Storage storage(home);
        storage.redirect_caches();
        root = storage.root();
    } catch (...) { return EXIT_FAILURE; } // Fail closed, before initializing toolkit caches.
    gdk_set_allowed_backends("wayland");
    auto* app = gtk_application_new("io.github.GraderGamer2.UndefinedFantasticTranslation", G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(activate), &root);
    const int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
