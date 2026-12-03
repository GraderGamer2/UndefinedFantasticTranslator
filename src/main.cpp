#include "core.hpp"
#include "instance_lock.hpp"
#include <cstdio>
#include <string_view>
#include "settings.hpp"
#ifdef UFT_HAVE_MODELS
#include "model_manager.hpp"
#include "model_catalog.hpp"
#include "catalog_filter.hpp"
#endif
#ifdef UFT_HAVE_NMT
#include "nmt.hpp"
#endif
#ifdef UFT_HAVE_LLM
#include "llm.hpp"
#include "llm_registry.hpp"
#endif
#include <memory>
#include <algorithm>
#include <cmath>
#include <gtk/gtk.h>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <utility>
#include <sys/stat.h>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

namespace {
constexpr const char* language_names[] = {"Auto detect (experimental)", "English", "Indonesian", "Japanese", "German", "Norwegian Bokmal", "Norwegian Nynorsk", "Chinese (Simplified)", "Korean", "Arabic", "French", "Spanish", nullptr};
constexpr const char* language_codes[] = {"auto", "en", "id", "ja", "de", "nb", "nn", "zh-Hans", "ko", "ar", "fr", "es"};
#ifdef UFT_HAVE_LLM
#ifdef UFT_HAVE_NMT
constexpr const char* modes[] = {"NMT only", "LLM only (preview)", "Hybrid (preview)", nullptr};
#else
constexpr const char* modes[] = {"NMT only (pending)", "LLM only (preview)", "Hybrid (unavailable)", nullptr};
#endif
constexpr const char* quants[] = {"Q4_K_M", "Q6_K", "Q8_0", nullptr};
#else
constexpr const char* modes[] = {"NMT only", "LLM only (pending)", "Hybrid (pending)", nullptr};
#endif
constexpr unsigned language_count = sizeof(language_codes) / sizeof(language_codes[0]);
struct Ui {
    std::filesystem::path root;
    GtkTextBuffer* source{};
    GtkTextBuffer* output{};
    GtkTextBuffer* alternative{};
    GtkTextBuffer* glossary{};
    GtkWidget* glossary_view{};
    GtkWidget* glossary_controls{};
    GtkLabel* dictionary_status{};
    GtkWidget* alternative_panel{};
    GtkWidget* alternative_copy{};
    GtkLabel* primary_label{};
    GtkLabel* alternative_label{};
    GtkLabel* checks_label{};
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
    GtkWidget* release_button{};
    GtkSpinButton* cpu_threads{};
    GtkCheckButton* retain_model{};
    GtkWidget* model_controls{};
    GtkDropDown* model_choice{};
    GtkCheckButton* model_license{};
    GtkCheckButton* remove_confirm{};
    GtkEntry* search{};
    GtkLabel* model_status{};
    GtkLabel* model_coverage{};
    bool chooser_open = false;
    bool model_operation = false;
    unsigned operation_id = 0;
#ifdef UFT_HAVE_MODELS
    uft::ModelManager manager;
    uft::catalog::VisibleModels visible_models=uft::catalog::matching(uft::catalog::Family::all,false,"","");
    GtkDropDown* model_family{};
    GtkCheckButton* model_pair_only{};
    GtkEntry* catalog_query{};
    bool rebuilding_catalog=false;
#endif
    bool busy = false;
    bool closing = false;
    bool cancel_requested = false;
    GtkDropDown* quant{};
    GtkDropDown* nmt_choice{};
    GtkSpinButton* gpu_layers{};
    std::unique_ptr<uft::Engine> engine;
    std::unique_ptr<uft::Engine> llm;
    uft::Controller controller;
    uft::Worker worker;
    explicit Ui(const std::filesystem::path& root)
      : root(root),
#ifdef UFT_HAVE_MODELS
        manager(root),
#endif
        engine(
#ifdef UFT_HAVE_NMT
          std::make_unique<uft::NllbEngine>(root / "Models/NMT/nllb-200-distilled-600M-ct2-int8",root / "Models/NMT/opus-mt-en-id-ct2-int8")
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
    gtk_widget_set_sensitive(u.release_button, !busy);
    gtk_widget_set_sensitive(u.source_view, !busy);
    gtk_widget_set_sensitive(u.glossary_controls, !busy);
    if (u.model_controls) gtk_widget_set_sensitive(u.model_controls, !busy);
}
void reset_candidates(Ui& u) {
    gtk_text_buffer_set_text(u.alternative, "", -1);
    gtk_widget_set_visible(u.alternative_panel,FALSE);
    gtk_widget_set_sensitive(u.alternative_copy,FALSE);
    gtk_label_set_text(u.primary_label,"Translation");
    gtk_label_set_text(u.checks_label,"");
}
void invalidate_result(Ui& u){
    if(gtk_text_buffer_get_char_count(u.output)==0&&gtk_text_buffer_get_char_count(u.alternative)==0)return;
    gtk_text_buffer_set_text(u.output,"",-1);
    reset_candidates(u);
    if(!u.busy)gtk_label_set_text(u.status,"Input or translation options changed. Translate again.");
}
struct Delivery {
    GWeakRef window;
    uft::Result result;
    bool model = false;
    bool release = false;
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
        else if (d.release) {
            gtk_label_set_text(u->status,d.result.cancelled ? "Release cancelled; model residency may have changed." :
                !d.result.error.empty() ? d.result.error.c_str() : "Resident model weights released. Next translation loads the model again.");
        }
        else if (d.model) {
            gtk_label_set_text(u->model_status, d.result.cancelled ? "Cancelled." :
                !d.result.error.empty() ? d.result.error.c_str() : d.result.text.c_str());
            gtk_label_set_text(u->status, "Ready.");
        }
        else if (u->cancel_requested || d.result.cancelled) gtk_label_set_text(u->status, "Cancelled.");
        else if (!d.result.error.empty()) gtk_label_set_text(u->status, d.result.error.c_str());
        else {
            gtk_text_buffer_set_text(u->output, d.result.text.c_str(), -1);
            const auto primary = d.result.primary_engine.empty() ? std::string("Translation") : d.result.primary_engine + " — displayed candidate";
            gtk_label_set_text(u->primary_label,primary.c_str());
            if(!d.result.alternative.empty()) {
                gtk_text_buffer_set_text(u->alternative,d.result.alternative.c_str(),-1);
                const auto label=d.result.alternative_engine+" — alternative";
                gtk_label_set_text(u->alternative_label,label.c_str());
                gtk_widget_set_visible(u->alternative_panel,TRUE);
                gtk_widget_set_sensitive(u->alternative_copy,TRUE);
            }
            std::string warnings;
            for(const auto& warning:d.result.warnings){if(!warnings.empty())warnings+='\n';warnings+=warning;}
            gtk_label_set_text(u->checks_label,warnings.c_str());
            gtk_label_set_text(u->status, "Translation complete. Review accuracy; structural checks are not semantic verification.");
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
void release_models(GtkButton*,gpointer data) {
    auto& u=*static_cast<Ui*>(data);
    if(u.busy||u.chooser_open)return;
    auto delivery=std::make_shared<Delivery>(u.window);
    delivery->release=true;
    auto* controller=&u.controller;
    if(!u.worker.submit_operation([controller](std::stop_token stop){
        uft::Result result;
        if(stop.stop_requested()){result.cancelled=true;return result;}
        controller->release_models();
        return result;
    },[delivery](uft::Result result){
        delivery->result=std::move(result);
        auto* handle=new std::shared_ptr<Delivery>(delivery);
        g_idle_add_full(G_PRIORITY_DEFAULT,[](gpointer p)->gboolean{
            return deliver(static_cast<std::shared_ptr<Delivery>*>(p)->get());
        },handle,[](gpointer p){delete static_cast<std::shared_ptr<Delivery>*>(p);});
    }))return;
    u.cancel_requested=false;u.model_operation=false;++u.operation_id;
    busy_state(u,true);
    gtk_label_set_text(u.status,"Releasing resident model weights...");
}
void save_preferences(GtkButton*, gpointer data) {
    auto& u=*static_cast<Ui*>(data);
    if(u.busy||u.chooser_open)return;
    try {
        uft::Settings s;
        s.source=gtk_drop_down_get_selected(u.from);s.target=gtk_drop_down_get_selected(u.to);
        s.mode=gtk_drop_down_get_selected(u.mode);s.threads=gtk_spin_button_get_value_as_int(u.cpu_threads);
        s.retain=gtk_check_button_get_active(u.retain_model);
        if(u.quant)s.quant=gtk_drop_down_get_selected(u.quant);
        if(u.nmt_choice)s.nmt_model=gtk_drop_down_get_selected(u.nmt_choice);
        uft::save_settings(u.root,s);
        gtk_label_set_text(u.status,"Preferences saved. GPU offload resets to CPU at startup.");
    } catch(const std::exception& e){gtk_label_set_text(u.status,e.what());}
}
void dictionary_action(Ui& u,bool save){
    if(u.busy||u.chooser_open)return;
    const auto from=gtk_drop_down_get_selected(u.from),to=gtk_drop_down_get_selected(u.to);
    if(from==0||from>=language_count||to>=language_count-1||from==to+1){
        gtk_label_set_text(u.dictionary_status,"Select two distinct explicit languages.");return;
    }
    try{
        if(save){
            if(gtk_text_buffer_get_char_count(u.glossary)>8*1024){
                gtk_label_set_text(u.dictionary_status,"Dictionary exceeds 8 KiB.");return;
            }
            uft::save_dictionary(u.root,language_codes[from],language_codes[to+1],read(u.glossary));
            gtk_label_set_text(u.dictionary_status,"Saved dictionary for this language pair. Saving empty text clears its entries.");
        }else{
            const auto value=uft::load_dictionary(u.root,language_codes[from],language_codes[to+1]);
            gtk_text_buffer_set_text(u.glossary,value.c_str(),-1);
            gtk_label_set_text(u.dictionary_status,value.empty()?"No saved entries for this pair.":"Loaded saved dictionary for this pair.");
        }
    }catch(const std::exception& e){gtk_label_set_text(u.dictionary_status,e.what());}
}
// At most one event per increasing integer percentage, never a periodic timer.
// A weak window reference and job ID reject delayed updates from old jobs.
struct TranslationProgress {
    GWeakRef window;
    unsigned id;
    int percent;
    TranslationProgress(GtkWindow* w,unsigned i,int p):id(i),percent(p){g_weak_ref_init(&window,G_OBJECT(w));}
    ~TranslationProgress(){g_weak_ref_clear(&window);}
};
void translate(GtkButton*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    if(u.busy||u.chooser_open)return;
    const auto from = gtk_drop_down_get_selected(u.from);
    const auto to = gtk_drop_down_get_selected(u.to);
    const auto mode = gtk_drop_down_get_selected(u.mode);
    if (from >= language_count || to >= language_count - 1 || mode > 2) {
        gtk_label_set_text(u.status, "Select languages and mode.");
        return;
    }
    // GTK stores Unicode characters, not UTF-8 byte lengths. This fast
    // guard prevents copying arbitrarily large buffers; the controller
    // still enforces the exact byte bound after conversion.
    if(gtk_text_buffer_get_char_count(u.source)>128*1024||
       gtk_text_buffer_get_char_count(u.glossary)>8*1024){
        gtk_label_set_text(u.status,"Source exceeds 128 KiB or glossary exceeds 8 KiB. Use smaller sections.");
        return;
    }
    uft::Request request;
    request.text = read(u.source);
    try{request.glossary=uft::quality::parse_glossary(read(u.glossary));}
    catch(const std::exception& e){gtk_label_set_text(u.status,e.what());return;}
    request.source = language_codes[from];
    request.target = language_codes[to + 1];
    request.mode = static_cast<uft::Mode>(mode);
    request.resources.cpu_threads = static_cast<unsigned>(gtk_spin_button_get_value_as_int(u.cpu_threads));
    request.resources.retain_model = gtk_check_button_get_active(u.retain_model);
    if(u.nmt_choice&&gtk_drop_down_get_selected(u.nmt_choice)==1)request.resources.nmt_model=uft::NmtModel::marian_en_id;
#ifdef UFT_HAVE_LLM
    if (request.mode == uft::Mode::llm || request.mode == uft::Mode::hybrid) {
        const auto index = gtk_drop_down_get_selected(u.quant);
        if (index >= uft::hymt::models.size()) {
            gtk_label_set_text(u.status, "Select a registered GGUF quantization.");
            return;
        }
        request.resources.llm_quant = uft::hymt::models[index].quant;
        request.resources.gpu_layers = gtk_spin_button_get_value_as_int(u.gpu_layers);
    }
#endif
    u.cancel_requested = false;
    u.model_operation = false;
    const auto id=++u.operation_id;
    // The shared delivery owns only a weak GObject reference. Main-context
    // dispatch never accesses a destroyed window and never performs inference.
    auto delivery = std::make_shared<Delivery>(u.window);
    auto* controller=&u.controller;
    auto* window=u.window;
    auto operation=[controller,window,id,request=std::move(request)](std::stop_token stop){
        int last=-1;
        return controller->translate(request,stop,[&](double f){
            if(!std::isfinite(f))return;
            const int percent=std::min(99,static_cast<int>(std::clamp(f,0.0,1.0)*100));
            if(percent<=last)return;
            last=percent;
            auto* msg=new TranslationProgress(window,id,percent);
            g_idle_add_full(G_PRIORITY_DEFAULT,[](gpointer p)->gboolean{
                auto& m=*static_cast<TranslationProgress*>(p);
                auto* w=g_weak_ref_get(&m.window);
                if(w){
                    auto* state=static_cast<Ui*>(g_object_get_data(G_OBJECT(w),"uft-ui"));
                    if(state&&state->busy&&!state->model_operation&&!state->cancel_requested&&state->operation_id==m.id){
                        const auto label="Translation work budget: "+std::to_string(m.percent)+"% (not a time estimate)";
                        gtk_label_set_text(state->status,label.c_str());
                    }
                    g_object_unref(w);
                }
                return G_SOURCE_REMOVE;
            },msg,[](gpointer p){delete static_cast<TranslationProgress*>(p);});
        });
    };
    if (!u.worker.submit_operation(std::move(operation), [delivery](uft::Result result) {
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
    reset_candidates(u);
    busy_state(u, true);
    gtk_label_set_text(u.status, mode==2 ? "Hybrid: translating independently with both engines..." : "Translating / loading model...");
}
#ifdef UFT_HAVE_MODELS
struct ModelProgress {
    GWeakRef window;
    unsigned id;
    int percent;
    ModelProgress(GtkWindow* w,unsigned i,int p):id(i),percent(p){g_weak_ref_init(&window,G_OBJECT(w));}
    ~ModelProgress(){g_weak_ref_clear(&window);}
};
std::size_t selected_model(const Ui& u){
    return u.visible_models.at(gtk_drop_down_get_selected(u.model_choice));
}
enum class ModelAction { search, inspect, download, remove, import_gguf, import_directory };
void model_action(Ui& u, ModelAction action, std::filesystem::path local={}) {
    if(u.busy||u.chooser_open)return;
    const auto index=selected_model(u);
    if(action!=ModelAction::search&&!uft::catalog::valid(index)){
        gtk_label_set_text(u.model_status,"Select a visible registered model first.");return;
    }
    const bool accepted=gtk_check_button_get_active(u.model_license);
    if((action==ModelAction::download||action==ModelAction::import_gguf||action==ModelAction::import_directory)&&!accepted) {
        gtk_label_set_text(u.model_status,"Read the selected model license and confirm eligibility first.");return;
    }
    if(action==ModelAction::remove&&!gtk_check_button_get_active(u.remove_confirm)) {
        gtk_label_set_text(u.model_status,"Confirm removal of selected model and partial files first.");return;
    }
    const std::string query=gtk_editable_get_text(GTK_EDITABLE(u.search));
    auto delivery=std::make_shared<Delivery>(u.window);
    delivery->model=true;
    u.cancel_requested=false;u.model_operation=true;
    const auto id=++u.operation_id;
    auto* state=&u;
    auto operation=[state,action,index,accepted,query,id,local=std::move(local)](std::stop_token stop)->uft::Result {
        if(action==ModelAction::search)return state->manager.search(query,stop);
        if(action==ModelAction::inspect)return state->manager.inspect(index,stop);
        if(action==ModelAction::remove){
            state->controller.release_models();
            return state->manager.remove(index,stop);
        }
        int last=-1;
        const uft::Progress report=[&](double f){
            if(!std::isfinite(f))return;
            const int percent=static_cast<int>(100*std::clamp(f,0.0,1.0));
            if(percent<=last)return;
            last=percent;
            auto* msg=new ModelProgress(state->window,id,percent);
            g_idle_add_full(G_PRIORITY_DEFAULT,[](gpointer p)->gboolean {
                auto& m=*static_cast<ModelProgress*>(p);
                auto* w=g_weak_ref_get(&m.window);
                if(w){
                    auto* s=static_cast<Ui*>(g_object_get_data(G_OBJECT(w),"uft-ui"));
                    if(s&&s->busy&&s->model_operation&&s->operation_id==m.id&&!s->cancel_requested){
                        const auto label="Transfer: "+std::to_string(m.percent)+"% (verification required before installation)";
                        gtk_label_set_text(s->model_status,label.c_str());
                    }
                    g_object_unref(w);
                }
                return G_SOURCE_REMOVE;
            },msg,[](gpointer p){delete static_cast<ModelProgress*>(p);});
        };
        if(action==ModelAction::import_gguf)return state->manager.import_gguf(index,local,accepted,stop,report);
        if(action==ModelAction::import_directory)return state->manager.import_directory(index,local,accepted,stop,report);
        return state->manager.download(index,accepted,stop,report);
    };
    if(!u.worker.submit_operation(std::move(operation),[delivery](uft::Result result){
        delivery->result=std::move(result);
        auto* handle=new std::shared_ptr<Delivery>(delivery);
        g_idle_add_full(G_PRIORITY_DEFAULT,[](gpointer p)->gboolean{
            return deliver(static_cast<std::shared_ptr<Delivery>*>(p)->get());
        },handle,[](gpointer p){delete static_cast<std::shared_ptr<Delivery>*>(p);});
    })){
        gtk_label_set_text(u.model_status,"Another operation is active.");return;
    }
    gtk_check_button_set_active(u.model_license,FALSE);
    gtk_check_button_set_active(u.remove_confirm,FALSE);
    busy_state(u,true);
    gtk_label_set_text(u.model_status,"Working...");
    gtk_label_set_text(u.status,"Model operation in progress. Cancel is available.");
}
void model_coverage(Ui& u) {
    const auto index=selected_model(u);
    const auto from=gtk_drop_down_get_selected(u.from),to=gtk_drop_down_get_selected(u.to);
    const std::string prefix=std::to_string(u.visible_models.count)+" registered model variants match. ";
    if(!uft::catalog::valid(index)){
        gtk_label_set_text(u.model_coverage,(prefix+"Select a model, or broaden the filters.").c_str());return;
    }
    const bool supported=from<language_count&&to<language_count-1&&
        uft::catalog::supports_pair(index,language_codes[from],language_codes[to+1]);
    std::string info=index==0?
        "NLLB: English, Indonesian, Japanese, German, Norwegian (both), Chinese, Korean, Arabic, French, Spanish.":
        index==uft::catalog::marian_index?"OPUS-MT: English to Indonesian only; experimental.":
        "HY-MT: English, Indonesian, Japanese, German, Chinese, Korean, Arabic, French, Spanish. Norwegian unsupported.";
    info+=supported?(from==0?" Possible source support; automatic detection must confirm.":" Selected pair supported."):
        " Selected pair unsupported.";
    gtk_label_set_text(u.model_coverage,(prefix+info).c_str());
}
void refresh_catalog(Ui& u){
    if(u.rebuilding_catalog)return;
    const auto old=selected_model(u);
    const auto from=gtk_drop_down_get_selected(u.from),to=gtk_drop_down_get_selected(u.to);
    const auto family=static_cast<uft::catalog::Family>(gtk_drop_down_get_selected(u.model_family));
    const auto next=uft::catalog::matching(family,gtk_check_button_get_active(u.model_pair_only),
        from<language_count?language_codes[from]:"",
        to<language_count-1?language_codes[to+1]:"",
        gtk_editable_get_text(GTK_EDITABLE(u.catalog_query)));
    bool identical=next.count==u.visible_models.count;
    for(std::size_t i=0;identical&&i<next.count;++i)identical=next.at(i)==u.visible_models.at(i);
    if(!identical){
        u.rebuilding_catalog=true;
        auto* rows=gtk_string_list_new(nullptr);
        for(std::size_t i=0;i<next.count;++i)gtk_string_list_append(rows,uft::catalog::labels[next.at(i)]);
        u.visible_models=next;
        gtk_drop_down_set_model(u.model_choice,G_LIST_MODEL(rows));
        g_object_unref(rows);
        const auto pos=next.position(old);
        gtk_drop_down_set_selected(u.model_choice,pos==uft::catalog::no_model?GTK_INVALID_LIST_POSITION:static_cast<guint>(pos));
        u.rebuilding_catalog=false;
        gtk_check_button_set_active(u.model_license,FALSE);
        gtk_check_button_set_active(u.remove_confirm,FALSE);
        if(u.model_status)gtk_label_set_text(u.model_status,"Catalog changed. Verify the selected model to check installation status.");
    }
    model_coverage(u);
}
void use_selected_model(GtkButton*,gpointer data){
    auto& u=*static_cast<Ui*>(data);
    if(u.busy||u.chooser_open)return;
    const auto index=selected_model(u);
    const auto from=gtk_drop_down_get_selected(u.from),to=gtk_drop_down_get_selected(u.to);
    if(!uft::catalog::valid(index)||from>=language_count||to>=language_count-1||
       !uft::catalog::supports_pair(index,language_codes[from],language_codes[to+1])){
        gtk_label_set_text(u.model_status,"Select a registered model compatible with the current languages.");return;
    }
    if(uft::catalog::directory_model(index)){
#ifdef UFT_HAVE_NMT
        gtk_drop_down_set_selected(u.nmt_choice,index==0?0:1);
        gtk_drop_down_set_selected(u.mode,0);
#else
        gtk_label_set_text(u.model_status,"NMT backend is not compiled in this build.");return;
#endif
    }else{
#ifdef UFT_HAVE_LLM
        gtk_drop_down_set_selected(u.quant,static_cast<guint>(index-1));
        gtk_drop_down_set_selected(u.mode,1);
#else
        gtk_label_set_text(u.model_status,"LLM backend is not compiled in this build.");return;
#endif
    }
    gtk_label_set_text(u.model_status,"Selected for translation. Install or verify the model separately; no download or inference started.");
}
void choose_local(GtkButton*,gpointer data) {
    auto& u=*static_cast<Ui*>(data);
    if(u.busy||u.chooser_open)return;
    const auto index=selected_model(u);
    if(!uft::catalog::valid(index)||!gtk_check_button_get_active(u.model_license)){
        gtk_label_set_text(u.model_status,"Select a registered model and accept its terms first.");return;
    }
    const bool folder=uft::catalog::directory_model(index);
    struct Choice {
        GWeakRef window;
        std::size_t index;
        bool folder;
        Choice(GtkWindow* w,std::size_t i,bool f):index(i),folder(f){g_weak_ref_init(&window,G_OBJECT(w));}
        ~Choice(){g_weak_ref_clear(&window);}
    };
    auto* choice=new Choice(u.window,index,folder);
    auto* dialog=gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog,folder?"Import registered local NMT folder":"Import registered local GGUF");
    gtk_file_dialog_set_modal(dialog,TRUE);
    u.chooser_open=true;
    const auto complete=+[](GObject* object,GAsyncResult* result,gpointer ptr){
        std::unique_ptr<Choice> choice(static_cast<Choice*>(ptr));
        GError* error=nullptr;
        auto* file=choice->folder?gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(object),result,&error):
            gtk_file_dialog_open_finish(GTK_FILE_DIALOG(object),result,&error);
        auto* w=g_weak_ref_get(&choice->window);
        if(w){
            auto* state=static_cast<Ui*>(g_object_get_data(G_OBJECT(w),"uft-ui"));
            if(state){
                state->chooser_open=false;
                if(file&&!state->busy&&selected_model(*state)==choice->index){
                    gchar* path=g_file_get_path(file);
                    if(path&&g_file_is_native(file))model_action(*state,choice->folder?ModelAction::import_directory:ModelAction::import_gguf,std::filesystem::path(path));
                    else gtk_label_set_text(state->model_status,"Only local filesystem models are supported.");
                    g_free(path);
                } else if(error&&!g_error_matches(error,GTK_DIALOG_ERROR,GTK_DIALOG_ERROR_DISMISSED)&&
                          !g_error_matches(error,G_IO_ERROR,G_IO_ERROR_CANCELLED)){
                    gtk_label_set_text(state->model_status,"File selection failed.");
                }
            }
            g_object_unref(w);
        }
        if(file)g_object_unref(file);
        if(error)g_error_free(error);
    };
    if(folder)gtk_file_dialog_select_folder(dialog,u.window,nullptr,complete,choice);
    else gtk_file_dialog_open(dialog,u.window,nullptr,complete,choice);
    g_object_unref(dialog);
}
#endif
void clear(GtkButton*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    gtk_text_buffer_set_text(u.source, "", -1);
    gtk_text_buffer_set_text(u.output, "", -1);
    gtk_text_buffer_set_text(u.glossary, "", -1);
    reset_candidates(u);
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
    auto previous = read(u.output);
    gtk_drop_down_set_selected(u.from, to + 1);
    gtk_drop_down_set_selected(u.to, from - 1);
    // The glossary is directional. Do not reuse old-direction terminology.
    gtk_text_buffer_set_text(u.glossary,"",-1);
    if (!previous.empty()) gtk_text_buffer_set_text(u.source, previous.c_str(), -1);
    gtk_text_buffer_set_text(u.output, "", -1);
    reset_candidates(u);
    gtk_label_set_text(u.status, "Languages swapped.");
}
void copy(GtkButton* button, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    auto value = read(u.output);
    if (value.empty()) return;
    gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(button)), value.c_str());
    if(!u.busy)gtk_label_set_text(u.status, "Copied translation.");
}
void copy_alternative(GtkButton* button,gpointer data) {
    auto& u=*static_cast<Ui*>(data);
    auto value=read(u.alternative);
    if(!value.empty())gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(button)),value.c_str());
}
GtkWidget* panel(const char* label, GtkTextBuffer** buffer, bool editable, GtkWidget** view_out = nullptr, GtkLabel** label_out = nullptr) {
    auto* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    auto* heading = gtk_label_new(label);
    if(label_out)*label_out=GTK_LABEL(heading);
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
    Ui* u=nullptr;
    try{u=new Ui(*static_cast<const std::filesystem::path*>(data));}
    catch(...){
        // Storage has already been validated and caches redirected.
        auto* error=gtk_box_new(GTK_ORIENTATION_VERTICAL,12);
        gtk_widget_set_margin_top(error,24);gtk_widget_set_margin_bottom(error,24);
        gtk_widget_set_margin_start(error,24);gtk_widget_set_margin_end(error,24);
        auto* message=gtk_label_new("Unable to initialize the translation interface or worker. Close this window and check available system resources.");
        gtk_label_set_wrap(GTK_LABEL(message),TRUE);
        gtk_box_append(GTK_BOX(error),message);
        gtk_window_set_child(GTK_WINDOW(window),error);
        gtk_window_present(GTK_WINDOW(window));
        return;
    }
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
    auto* resource_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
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
    gtk_box_append(GTK_BOX(controls_group),resource_row);
    gtk_box_append(GTK_BOX(resource_row), gtk_label_new("CPU threads"));
    u->cpu_threads = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(1, 16, 1));
    gtk_spin_button_set_value(u->cpu_threads, 8);
    gtk_spin_button_set_numeric(u->cpu_threads, TRUE);
    gtk_widget_set_tooltip_text(GTK_WIDGET(u->cpu_threads), "Number of CPU inference threads (changes take effect on the next translation).");
    gtk_box_append(GTK_BOX(resource_row), GTK_WIDGET(u->cpu_threads));
    u->retain_model = GTK_CHECK_BUTTON(gtk_check_button_new_with_label("Keep model loaded"));
    gtk_check_button_set_active(u->retain_model, TRUE);
    gtk_widget_set_tooltip_text(GTK_WIDGET(u->retain_model), "Uncheck to unload the model when the next translation finishes, reducing idle memory usage.");
    gtk_box_append(GTK_BOX(resource_row), GTK_WIDGET(u->retain_model));
#ifdef UFT_HAVE_NMT
    auto* nmt_row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(controls_group),nmt_row);
    gtk_box_append(GTK_BOX(nmt_row),gtk_label_new("NMT model"));
    const char* nmt_labels[]={"NLLB-200 INT8 (default)","OPUS-MT EN → ID INT8 (experimental)",nullptr};
    u->nmt_choice=GTK_DROP_DOWN(gtk_drop_down_new_from_strings(nmt_labels));
    gtk_box_append(GTK_BOX(nmt_row),GTK_WIDGET(u->nmt_choice));
    gtk_widget_set_tooltip_text(GTK_WIDGET(u->nmt_choice),"OPUS-MT supports English to Indonesian only. Save preferences to retain the selected model.");
#endif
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
        const auto selected = gtk_drop_down_get_selected(state->mode);
        const bool llm_mode = selected == 1 || selected == 2;
        gtk_widget_set_sensitive(GTK_WIDGET(state->quant), llm_mode);
        gtk_widget_set_sensitive(GTK_WIDGET(state->gpu_layers), llm_mode);
    }), u);
    gtk_widget_set_sensitive(GTK_WIDGET(u->quant), FALSE);
    gtk_widget_set_sensitive(GTK_WIDGET(u->gpu_layers), FALSE);
#endif
#ifdef UFT_HAVE_MODELS
    auto* expander=gtk_expander_new("Hugging Face model manager");
    gtk_box_append(GTK_BOX(layout),expander);
    auto* models_box=gtk_box_new(GTK_ORIENTATION_VERTICAL,6);
    u->model_controls=models_box;
    gtk_expander_set_child(GTK_EXPANDER(expander),models_box);
    auto* search_row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(models_box),search_row);
    u->search=GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(u->search,"Search approved Hugging Face repositories");
    gtk_entry_set_max_length(u->search,128);
    gtk_widget_set_hexpand(GTK_WIDGET(u->search),TRUE);
    gtk_box_append(GTK_BOX(search_row),GTK_WIDGET(u->search));
    button(search_row,"Search Hugging Face",G_CALLBACK(+[](GtkButton*,gpointer p){model_action(*static_cast<Ui*>(p),ModelAction::search);}),u);
    auto* filters=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(models_box),filters);
    u->catalog_query=GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(u->catalog_query,"Filter registered models (offline)");
    gtk_entry_set_max_length(u->catalog_query,128);
    gtk_widget_set_hexpand(GTK_WIDGET(u->catalog_query),TRUE);
    gtk_box_append(GTK_BOX(filters),GTK_WIDGET(u->catalog_query));
    const char* families[]={"All families","NMT","LLM",nullptr};
    u->model_family=GTK_DROP_DOWN(gtk_drop_down_new_from_strings(families));
    gtk_box_append(GTK_BOX(filters),GTK_WIDGET(u->model_family));
    u->model_pair_only=GTK_CHECK_BUTTON(gtk_check_button_new_with_label("Selected languages only"));
    gtk_box_append(GTK_BOX(filters),GTK_WIDGET(u->model_pair_only));
    u->model_choice=GTK_DROP_DOWN(gtk_drop_down_new_from_strings(uft::catalog::dropdown.data()));
    gtk_box_append(GTK_BOX(models_box),GTK_WIDGET(u->model_choice));
    u->model_coverage=GTK_LABEL(gtk_label_new(""));
    gtk_label_set_wrap(u->model_coverage,TRUE);gtk_label_set_xalign(u->model_coverage,0);
    gtk_box_append(GTK_BOX(models_box),GTK_WIDGET(u->model_coverage));
    auto* license=gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(license),"<a href=\"https://huggingface.co/facebook/nllb-200-distilled-600M\">NLLB model terms (CC BY-NC 4.0)</a> | <a href=\"https://huggingface.co/tencent/HY-MT1.5-1.8B/blob/main/License.txt\">HY-MT license (excludes EU, UK, South Korea)</a> | <a href=\"https://huggingface.co/manancode/opus-mt-en-id-ctranslate2-android\">OPUS-MT conversion terms</a> | <a href=\"https://huggingface.co/Helsinki-NLP/opus-mt-en-id\">OPUS-MT original terms</a>");
    gtk_label_set_wrap(GTK_LABEL(license),TRUE);
    gtk_label_set_xalign(GTK_LABEL(license),0);
    gtk_box_append(GTK_BOX(models_box),license);
    u->model_license=GTK_CHECK_BUTTON(gtk_check_button_new_with_label("I reviewed and accept the selected model license and am eligible to use it."));
    gtk_box_append(GTK_BOX(models_box),GTK_WIDGET(u->model_license));
    auto* model_actions=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(models_box),model_actions);
    button(model_actions,"Download / resume",G_CALLBACK(+[](GtkButton*,gpointer p){model_action(*static_cast<Ui*>(p),ModelAction::download);}),u);
    button(model_actions,"Import local model",G_CALLBACK(choose_local),u);
    button(model_actions,"Use selected model",G_CALLBACK(use_selected_model),u);
    button(model_actions,"Verify installed",G_CALLBACK(+[](GtkButton*,gpointer p){model_action(*static_cast<Ui*>(p),ModelAction::inspect);}),u);
    u->remove_confirm=GTK_CHECK_BUTTON(gtk_check_button_new_with_label("Confirm removal"));
    auto* removal_row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(models_box),removal_row);
    gtk_box_append(GTK_BOX(removal_row),GTK_WIDGET(u->remove_confirm));
    button(removal_row,"Remove",G_CALLBACK(+[](GtkButton*,gpointer p){model_action(*static_cast<Ui*>(p),ModelAction::remove);}),u);
    g_signal_connect(u->model_choice,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){
        auto* s=static_cast<Ui*>(p);
        if(s->rebuilding_catalog)return;
        gtk_check_button_set_active(s->model_license,FALSE);
        gtk_check_button_set_active(s->remove_confirm,FALSE);
        model_coverage(*s);
        if(s->model_status)gtk_label_set_text(s->model_status,"Selection changed. Verify the selected model to check installation status.");
    }),u);
    for(auto* selector:{u->from,u->to,u->model_family})g_signal_connect(selector,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){refresh_catalog(*static_cast<Ui*>(p));}),u);
    g_signal_connect(u->catalog_query,"changed",G_CALLBACK(+[](GtkEditable*,gpointer p){refresh_catalog(*static_cast<Ui*>(p));}),u);
    g_signal_connect(u->model_pair_only,"toggled",G_CALLBACK(+[](GtkCheckButton*,gpointer p){refresh_catalog(*static_cast<Ui*>(p));}),u);
    refresh_catalog(*u);
    u->model_status=GTK_LABEL(gtk_label_new("No network request until Search or Download is clicked."));
    gtk_label_set_wrap(u->model_status,TRUE);gtk_label_set_xalign(u->model_status,0);
    gtk_box_append(GTK_BOX(models_box),GTK_WIDGET(u->model_status));
#endif
    auto* panes = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_set_homogeneous(GTK_BOX(panes), TRUE);
    gtk_widget_set_vexpand(panes, TRUE);
    gtk_box_append(GTK_BOX(panes), panel("Source text", &u->source, true, &u->source_view));
    gtk_box_append(GTK_BOX(panes), panel("Translation", &u->output, false, nullptr, &u->primary_label));
    u->alternative_panel=panel("Alternative", &u->alternative, false, nullptr, &u->alternative_label);
    gtk_box_append(GTK_BOX(panes), u->alternative_panel);
    gtk_widget_set_visible(u->alternative_panel,FALSE);
    gtk_box_append(GTK_BOX(layout), panes);
    auto* glossary_expander=gtk_expander_new("Glossary / saved dictionary (source => expected target)");
    auto* glossary_box=gtk_box_new(GTK_ORIENTATION_VERTICAL,4);
    u->glossary_controls=glossary_box;
    gtk_expander_set_child(GTK_EXPANDER(glossary_expander),glossary_box);
    auto* glossary_hint=gtk_label_new("One exact phrase pair per line. Advisory checks only. Save explicitly to retain a dictionary for this language pair.");
    gtk_label_set_wrap(GTK_LABEL(glossary_hint),TRUE);gtk_label_set_xalign(GTK_LABEL(glossary_hint),0);
    gtk_box_append(GTK_BOX(glossary_box),glossary_hint);
    auto* glossary_scroll=gtk_scrolled_window_new();
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(glossary_scroll),84);
    u->glossary_view=gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(u->glossary_view),GTK_WRAP_WORD_CHAR);
    u->glossary=gtk_text_view_get_buffer(GTK_TEXT_VIEW(u->glossary_view));
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(glossary_scroll),u->glossary_view);
    gtk_box_append(GTK_BOX(glossary_box),glossary_scroll);
    auto* dictionary_actions=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    button(dictionary_actions,"Load saved dictionary",G_CALLBACK(+[](GtkButton*,gpointer p){dictionary_action(*static_cast<Ui*>(p),false);}),u);
    button(dictionary_actions,"Save / replace dictionary",G_CALLBACK(+[](GtkButton*,gpointer p){dictionary_action(*static_cast<Ui*>(p),true);}),u);
    gtk_box_append(GTK_BOX(glossary_box),dictionary_actions);
    u->dictionary_status=GTK_LABEL(gtk_label_new("No automatic load or save. Changing language pair clears unsaved glossary text."));
    gtk_label_set_wrap(u->dictionary_status,TRUE);gtk_label_set_xalign(u->dictionary_status,0);
    gtk_box_append(GTK_BOX(glossary_box),GTK_WIDGET(u->dictionary_status));
    for(auto* selector:{u->from,u->to})g_signal_connect(selector,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){
        auto* state=static_cast<Ui*>(p);
        gtk_text_buffer_set_text(state->glossary,"",-1);
        gtk_label_set_text(state->dictionary_status,"Language pair changed; load its saved dictionary or enter new terms.");
    }),u);
    gtk_box_append(GTK_BOX(layout),glossary_expander);
    auto* actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    u->translate_button = button(actions, "Translate", G_CALLBACK(translate), u);
    u->cancel_button = button(actions, "Cancel", G_CALLBACK(cancel), u);
    gtk_widget_set_sensitive(u->cancel_button, FALSE);
    u->clear_button = button(actions, "Clear", G_CALLBACK(clear), u);
    button(actions, "Copy translation", G_CALLBACK(copy), u);
    button(actions,"Save preferences",G_CALLBACK(save_preferences),u);
    u->release_button=button(actions,"Release models",G_CALLBACK(release_models),u);
    gtk_widget_set_tooltip_text(u->release_button,"Unload resident model weights now without clearing translation text.");
    u->alternative_copy=button(actions,"Copy alternative",G_CALLBACK(copy_alternative),u);
    gtk_widget_set_sensitive(u->alternative_copy,FALSE);
    gtk_box_append(GTK_BOX(layout), actions);
    u->status = GTK_LABEL(gtk_label_new("Ready. Install the selected translation model as described in README."));
    gtk_label_set_xalign(u->status, 0);
    gtk_label_set_wrap(u->status, TRUE);
    gtk_box_append(GTK_BOX(layout), GTK_WIDGET(u->status));
    auto* checks=gtk_expander_new("Translation checks / uncertainties");
    gtk_expander_set_expanded(GTK_EXPANDER(checks),TRUE);
    u->checks_label=GTK_LABEL(gtk_label_new(""));
    gtk_label_set_wrap(u->checks_label,TRUE);
    gtk_label_set_xalign(u->checks_label,0);
    gtk_label_set_selectable(u->checks_label,TRUE);
    gtk_expander_set_child(GTK_EXPANDER(checks),GTK_WIDGET(u->checks_label));
    gtk_box_append(GTK_BOX(layout),checks);
    try {
        const auto s=uft::load_settings(u->root);
        gtk_drop_down_set_selected(u->from,s.source);gtk_drop_down_set_selected(u->to,s.target);
        gtk_spin_button_set_value(u->cpu_threads,s.threads);gtk_check_button_set_active(u->retain_model,s.retain);
        if(u->nmt_choice)gtk_drop_down_set_selected(u->nmt_choice,s.nmt_model);
#ifdef UFT_HAVE_LLM
        gtk_drop_down_set_selected(u->quant,s.quant);
#ifdef UFT_HAVE_NMT
        gtk_drop_down_set_selected(u->mode,s.mode);
#else
        gtk_drop_down_set_selected(u->mode,s.mode==1?1:0);
#endif
#endif
    }catch(const std::exception&){gtk_label_set_text(u->status,"Preferences invalid or unreadable; using defaults. Save preferences to replace a regular invalid file.");}
    // Connect only after all output/status widgets and saved preferences exist.
    // Invalidate visible results on input changes, without reading/copying
    // the full source on every keystroke or scheduling a timer.
    g_signal_connect(u->source,"changed",G_CALLBACK(+[](GtkTextBuffer*,gpointer p){invalidate_result(*static_cast<Ui*>(p));}),u);
    g_signal_connect(u->glossary,"changed",G_CALLBACK(+[](GtkTextBuffer*,gpointer p){invalidate_result(*static_cast<Ui*>(p));}),u);
    for(auto* selector:{u->from,u->to,u->mode,u->quant,u->nmt_choice})
        if(selector)g_signal_connect(selector,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){invalidate_result(*static_cast<Ui*>(p));}),u);
    gtk_window_present(GTK_WINDOW(window));
}
// Explicit opt-in diagnostic. No test data, idle source or logging is
// created on a normal application launch. Tests run after the real
// production activation callback has constructed and presented the window.
gboolean check_wayland_ui(gpointer data){
    auto* app=GTK_APPLICATION(data);
    auto* w=gtk_application_get_active_window(app);
    if(!w){auto* windows=gtk_application_get_windows(app);if(windows)w=GTK_WINDOW(windows->data);}
    int code=7;
    try{
        auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        require(w!=nullptr,"No active GTK window.");
        require(gtk_widget_get_realized(GTK_WIDGET(w))&&gtk_widget_get_mapped(GTK_WIDGET(w)),"Window was not realized/mapped.");
        auto* display=gtk_widget_get_display(GTK_WIDGET(w));
        require(display&&std::string_view(G_OBJECT_TYPE_NAME(display))=="GdkWaylandDisplay","Display is not Wayland.");
        auto* u=static_cast<Ui*>(g_object_get_data(G_OBJECT(w),"uft-ui"));
        require(u!=nullptr,"UI initialization failed.");
        gtk_drop_down_set_selected(u->from,1);gtk_drop_down_set_selected(u->to,1);
        gtk_text_buffer_set_text(u->source,"日本語\nالعربية",-1);
        require(read(u->source)=="日本語\nالعربية","Multilingual buffer round trip failed.");
        gtk_text_buffer_set_text(u->output,"Selamat pagi.",-1);
        gtk_text_buffer_set_text(u->alternative,"Alternatif",-1);
        gtk_widget_set_visible(u->alternative_panel,TRUE);
        gtk_text_buffer_set_text(u->glossary,"device => perangkat",-1);
        require(read(u->output).empty()&&read(u->alternative).empty()&&!gtk_widget_get_visible(u->alternative_panel),"Glossary change left stale output.");
        gtk_text_buffer_set_text(u->output,"Selamat pagi.",-1);
        swap(nullptr,u);
        require(read(u->source)=="Selamat pagi."&&read(u->output).empty()&&
                gtk_drop_down_get_selected(u->from)==2&&gtk_drop_down_get_selected(u->to)==0&&
                read(u->glossary).empty(),"Swap lost the translated text or retained stale state.");
        gtk_text_buffer_set_text(u->output,"Old output",-1);
        gtk_text_buffer_set_text(u->source,"New input",-1);
        require(read(u->output).empty(),"Input edit left stale output.");
        gtk_drop_down_set_selected(u->from,1);gtk_drop_down_set_selected(u->to,1);
        gtk_drop_down_set_selected(u->mode,0);
        gtk_text_buffer_set_text(u->output,"Old candidate",-1);
        gtk_drop_down_set_selected(u->mode,1);
        require(read(u->output).empty(),"Engine change left stale output.");
#ifdef UFT_HAVE_MODELS
        gtk_drop_down_set_selected(u->model_family,0);
        gtk_editable_set_text(GTK_EDITABLE(u->catalog_query),"");
        gtk_drop_down_set_selected(u->model_choice,0);
        gtk_check_button_set_active(u->model_license,TRUE);
        gtk_editable_set_text(GTK_EDITABLE(u->catalog_query),"OPUS");
        require(selected_model(*u)==uft::catalog::no_model&&!gtk_check_button_get_active(u->model_license),
                "Filtered catalog retained hidden selection or consent.");
        gtk_drop_down_set_selected(u->model_choice,0);
        require(selected_model(*u)==uft::catalog::marian_index,"Filtered catalog index incorrect.");
#ifdef UFT_HAVE_NMT
        use_selected_model(nullptr,u);
        require(gtk_drop_down_get_selected(u->nmt_choice)==1&&gtk_drop_down_get_selected(u->mode)==0,
                "Catalog model selection did not select correct engine.");
#endif
#endif
        busy_state(*u,true);
        require(!gtk_widget_get_sensitive(u->translate_button)&&gtk_widget_get_sensitive(u->cancel_button)&&
                !gtk_widget_get_sensitive(u->source_view),"Busy controls inconsistent.");
        busy_state(*u,false);
        require(gtk_widget_get_sensitive(u->translate_button)&&!gtk_widget_get_sensitive(u->cancel_button),"Ready controls inconsistent.");
        clear(nullptr,u);
        require(read(u->source).empty()&&read(u->output).empty(),"Clear did not reset text.");
        const std::string oversized(128*1024+1,'x');
        gtk_text_buffer_set_text(u->source,oversized.c_str(),-1);
        translate(nullptr,u);
        require(!u->busy&&std::string_view(gtk_label_get_text(u->status)).starts_with("Source exceeds"),
                "Oversized GUI buffer was submitted.");
        clear(nullptr,u);
        // Exercise the actual serialized worker and delivery callback without
        // loading a model. Cancellation can legitimately race completion.
        release_models(nullptr,u);
        require(u->busy,"Release operation was not submitted.");
        cancel(nullptr,u);
        require(u->cancel_requested&&!gtk_widget_get_sensitive(u->cancel_button),"Cancellation controls inconsistent.");
        g_signal_connect(u->status,"notify::label",G_CALLBACK(+[](GObject* label,GParamSpec*,gpointer data){
            auto* app=GTK_APPLICATION(data);
            auto* window=gtk_application_get_active_window(app);
            if(!window){auto* windows=gtk_application_get_windows(app);if(windows)window=GTK_WINDOW(windows->data);}
            auto* state=window?static_cast<Ui*>(g_object_get_data(G_OBJECT(window),"uft-ui")):nullptr;
            if(state&&state->busy)return;
            const std::string_view message=gtk_label_get_text(GTK_LABEL(label));
            const bool ok=state&&gtk_widget_get_sensitive(state->translate_button)&&
                !gtk_widget_get_sensitive(state->cancel_button)&&
                (message.starts_with("Resident model weights released.")||message.starts_with("Release cancelled;"));
            if(ok)std::puts("wayland_ui_contract=passed\nwayland_worker_delivery=passed");
            else std::fputs("Wayland worker delivery diagnostic failed.\n",stderr);
            g_object_set_data(G_OBJECT(app),"uft-wayland-result",GINT_TO_POINTER(ok?1:8));
            // Exit outside the production delivery callback.
            g_idle_add_full(G_PRIORITY_DEFAULT_IDLE,+[](gpointer p)->gboolean{
                auto* app=GTK_APPLICATION(p);
                auto* windows=gtk_application_get_windows(app);
                if(windows)gtk_window_destroy(GTK_WINDOW(windows->data));
                g_application_quit(G_APPLICATION(app));
                return G_SOURCE_REMOVE;
            },g_object_ref(app),g_object_unref);
        }),app);
        return G_SOURCE_REMOVE;
    }catch(const std::exception& e){std::fprintf(stderr,"Wayland UI diagnostic: %s\n",e.what());}
    catch(...){std::fputs("Wayland UI diagnostic failed.\n",stderr);}
    g_object_set_data(G_OBJECT(app),"uft-wayland-result",GINT_TO_POINTER(code+1));
    if(w)gtk_window_destroy(w);
    g_application_quit(G_APPLICATION(app));
    return G_SOURCE_REMOVE;
}
// Opt-in installed NLLB test under the real GUI/worker path. All transitions
// are driven by production status delivery, never a periodic timer.
#ifdef UFT_HAVE_NMT
struct WaylandNmtCheck {
    GtkApplication* app;
    Ui* ui;
    unsigned stage=0;
    bool awaiting=false;
    bool saw_progress=false;
    std::string first;
};
void finish_nmt_check(WaylandNmtCheck& c,bool ok,const char* reason){
    c.awaiting=false;
    if(ok)std::puts("wayland_nmt_lifecycle=passed");
    else std::fprintf(stderr,"Wayland NMT diagnostic: %s\n",reason);
    g_object_set_data(G_OBJECT(c.app),"uft-wayland-result",GINT_TO_POINTER(ok?1:9));
    gtk_window_destroy(c.ui->window);
    g_application_quit(G_APPLICATION(c.app));
}
gboolean advance_nmt_check(gpointer data){
    auto& c=*static_cast<WaylandNmtCheck*>(data);
    auto* window=gtk_application_get_active_window(c.app);
    if(!window){auto* windows=gtk_application_get_windows(c.app);if(windows)window=GTK_WINDOW(windows->data);}
    if(!window||g_object_get_data(G_OBJECT(window),"uft-ui")!=c.ui){
        g_object_set_data(G_OBJECT(c.app),"uft-wayland-result",GINT_TO_POINTER(9));
        g_application_quit(G_APPLICATION(c.app));return G_SOURCE_REMOVE;
    }
    auto& u=*c.ui;
    try{
        auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const std::string_view status=gtk_label_get_text(u.status);
        require(!u.busy&&gtk_widget_get_sensitive(u.translate_button)&&!gtk_widget_get_sensitive(u.cancel_button),"Worker did not restore ready controls.");
        auto submit=[&](const char* text){
            gtk_text_buffer_set_text(u.source,text,-1);
            translate(nullptr,&u);
            require(u.busy&&!gtk_widget_get_sensitive(u.translate_button)&&gtk_widget_get_sensitive(u.cancel_button),"Translation was not submitted.");
            c.awaiting=true;
        };
        if(c.stage==0){
            require(status.starts_with("Translation complete.")&&c.saw_progress,"Initial inference or progress delivery failed.");
            c.first=read(u.output);
            const auto boundary=c.first.find("\n");
            require(boundary!=std::string::npos&&boundary>0&&c.first.substr(0,boundary)==c.first.substr(boundary+1)&&
                    uft::quality::has_text(c.first)&&c.first!="Good morning.\nGood morning."&&
                    std::string_view(gtk_label_get_text(u.primary_label)).starts_with("NMT")&&read(u.alternative).empty(),
                    "Initial output or repeated-line assembly failed.");
            std::puts("wayland_nmt_translation_and_progress=passed");
            c.stage=1;
            submit("The library is open today.\nThe garden needs water.\nThe train is arriving.\nThe report is ready.");
            // Cancel on the first actual progress event in the main context.
        }else if(c.stage==1){
            require(status=="Cancelled."&&read(u.output).empty()&&read(u.alternative).empty()&&u.cancel_requested,
                    "Cancellation exposed a result or did not restore controls.");
            std::puts("wayland_nmt_cancel_delivery=passed");
            c.stage=2;submit("Good morning.\nGood morning.");
        }else if(c.stage==2){
            require(status.starts_with("Translation complete.")&&read(u.output)==c.first,"Post-cancellation recovery failed.");
            c.stage=3;release_models(nullptr,&u);
            require(u.busy,"Release was not submitted.");
            c.awaiting=true;
        }else if(c.stage==3){
            require(status.starts_with("Resident model weights released.")&&read(u.output)==c.first,"Release changed visible output or failed.");
            c.stage=4;gtk_check_button_set_active(u.retain_model,FALSE);
            submit("Good morning.\nGood morning.");
        }else{
            require(status.starts_with("Translation complete.")&&read(u.output)==c.first,"Reload after release failed.");
            std::puts("wayland_nmt_recovery_and_reload=passed");
            finish_nmt_check(c,true,"");return G_SOURCE_REMOVE;
        }
    }catch(const std::exception& e){finish_nmt_check(c,false,e.what());}
    catch(...){finish_nmt_check(c,false,"Unexpected diagnostic failure.");}
    return G_SOURCE_REMOVE;
}
gboolean check_wayland_nmt(gpointer data){
    auto* app=GTK_APPLICATION(data);
    auto* window=gtk_application_get_active_window(app);
    if(!window){auto* windows=gtk_application_get_windows(app);if(windows)window=GTK_WINDOW(windows->data);}
    auto* u=window?static_cast<Ui*>(g_object_get_data(G_OBJECT(window),"uft-ui")):nullptr;
    if(!u||!gtk_widget_get_mapped(GTK_WIDGET(window))||
       std::string_view(G_OBJECT_TYPE_NAME(gtk_widget_get_display(GTK_WIDGET(window))))!="GdkWaylandDisplay"){
        g_object_set_data(G_OBJECT(app),"uft-wayland-result",GINT_TO_POINTER(9));
        if(window)gtk_window_destroy(window);
        g_application_quit(G_APPLICATION(app));return G_SOURCE_REMOVE;
    }
    // State belongs to the app, which outlives the mapped test window and
    // all its status signals. The initial operation is submitted before
    // installing the observer; delivery only runs after returning to GTK.
    auto* c=new WaylandNmtCheck{app,u,0,false,false,{}};
    g_object_set_data_full(G_OBJECT(app),"uft-nmt-check",c,[](gpointer p){delete static_cast<WaylandNmtCheck*>(p);});
    try{
        gtk_drop_down_set_selected(u->from,1);gtk_drop_down_set_selected(u->to,1);
        gtk_drop_down_set_selected(u->mode,0);gtk_drop_down_set_selected(u->nmt_choice,0);
        gtk_spin_button_set_value(u->cpu_threads,2);gtk_check_button_set_active(u->retain_model,TRUE);
        gtk_text_buffer_set_text(u->source,"Good morning.\nGood morning.",-1);
        translate(nullptr,u);
        if(!u->busy)throw std::runtime_error("Initial translation was not submitted.");
        c->awaiting=true;
        g_signal_connect(u->status,"notify::label",G_CALLBACK(+[](GObject* label,GParamSpec*,gpointer p){
            auto& c=*static_cast<WaylandNmtCheck*>(p);
            if(!c.awaiting)return;
            const std::string_view status=gtk_label_get_text(GTK_LABEL(label));
            if(c.ui->busy){
                if(status.starts_with("Translation work budget: ")){
                    if(c.stage==0)c.saw_progress=true;
                    if(c.stage==1&&!c.ui->cancel_requested)cancel(nullptr,c.ui);
                }
                return;
            }
            c.awaiting=false;
            // Do not submit a new job or destroy a window inside deliver().
            g_idle_add_full(G_PRIORITY_DEFAULT_IDLE,advance_nmt_check,&c,nullptr);
        }),c);
    }catch(const std::exception& e){finish_nmt_check(*c,false,e.what());}
    catch(...){finish_nmt_check(*c,false,"Unexpected initialization failure.");}
    return G_SOURCE_REMOVE;
}
#endif
}
int main(int argc, char** argv) {
    ::umask(0077);
    const bool diagnostic=argc==2&&std::string_view(argv[1])=="--check-startup";
    const bool wayland_check=argc==2&&std::string_view(argv[1])=="--check-wayland";
    const bool nmt_check=argc==3&&std::string_view(argv[1])=="--check-wayland-nmt"&&std::string_view(argv[2])=="--accept-model-terms";
#ifndef UFT_HAVE_NMT
    if(nmt_check)return 2;
#endif
    const bool gui_check=wayland_check||nmt_check;
    auto finish=[&](int code,const char* message){
        // Explicit terminal diagnostic only; ordinary launches write no
        // application log, and these fixed messages contain no user paths.
        if(diagnostic||gui_check)std::fprintf(code?stderr:stdout,"%s\n",message);
        return code;
    };
    const char* home=std::getenv("HOME");
    if(!home||!*home)return finish(2,"HOME is missing.");
    std::filesystem::path root;
    try {
        uft::Storage storage(home);
        storage.redirect_caches();
        root=storage.root();
    }catch(...){return finish(3,"Application storage is unsafe or cannot be initialized.");}
    // The same lock is shared with the offline benchmark.
    uft::InstanceLock lock(root/"State/instance.lock");
    switch(lock.status()){
        case uft::LockStatus::unsafe:return finish(4,"Application instance lock is unsafe.");
        case uft::LockStatus::busy:return finish(5,"Another translator or benchmark instance is active.");
        case uft::LockStatus::unavailable:return finish(6,"Cannot open or acquire application instance lock.");
        case uft::LockStatus::acquired:break;
    }
    if(diagnostic)return finish(0,"Storage and instance lock checks passed. Wayland and inference were not tested.");
    gdk_set_allowed_backends("wayland");
    auto* app=gtk_application_new("io.github.GraderGamer2.UndefinedFantasticTranslation",G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app,"activate",G_CALLBACK(activate),&root);
    if(wayland_check){
        g_signal_connect_after(app,"activate",G_CALLBACK(+[](GtkApplication* a,gpointer){
            g_idle_add_full(G_PRIORITY_DEFAULT_IDLE,check_wayland_ui,g_object_ref(a),g_object_unref);
        }),nullptr);
    }
#ifdef UFT_HAVE_NMT
    if(nmt_check){
        g_signal_connect_after(app,"activate",G_CALLBACK(+[](GtkApplication* a,gpointer){
            g_idle_add_full(G_PRIORITY_DEFAULT_IDLE,check_wayland_nmt,g_object_ref(a),g_object_unref);
        }),nullptr);
    }
#endif
    const int status=g_application_run(G_APPLICATION(app),gui_check?1:argc,argv);
    const int checked=GPOINTER_TO_INT(g_object_get_data(G_OBJECT(app),"uft-wayland-result"));
    g_object_unref(app);
    return gui_check?(status?status:(checked?checked-1:7)):status;
}
