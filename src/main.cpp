#include "core.hpp"
#include "detection.hpp"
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
    GtkWidget* swap_button{};
    GtkWidget* cancel_button{};
    GtkWidget* controls{};
    GtkWidget* source_view{};
    GtkWidget* clear_button{};
    GtkWidget* release_button{};
    GtkSpinButton* cpu_threads{};
    GtkCheckButton* retain_model{};
    GtkWidget* model_controls{};
    GtkWindow* model_window{};
    GtkWidget* model_open_button{};
    GtkWidget* model_download_button{};
    GtkWidget* model_cancel_button{};
    GtkWidget* model_close_button{};
    GtkLabel* active_models{};
    GtkListBox* model_choice{};
    GtkLabel* selected_license{};
    GtkLabel* selected_installation{};
    GtkWidget* model_details{};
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
    uft::catalog::Family model_family=uft::catalog::Family::nmt;
    GtkToggleButton* nmt_tab{};
    GtkToggleButton* llm_tab{};
    GtkCheckButton* model_pair_only{};
    GtkEntry* catalog_query{};
    bool rebuilding_catalog=false;
#endif
    bool busy = false;
    bool closing = false;
    bool cancel_requested = false;
    unsigned quant=0;
    unsigned nmt_choice=0;
#ifndef UFT_HAVE_MODELS
    GtkDropDown* manual_nmt_choice{};
    GtkDropDown* manual_quant{};
#endif
    unsigned last_explicit_source=1;
    std::string resolved_source;
    GtkCheckButton* cpu_only{};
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
#ifdef UFT_HAVE_MODELS
void update_model_details(Ui&);
void update_active_models(Ui&);
#endif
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
    if (u.model_cancel_button) gtk_widget_set_sensitive(u.model_cancel_button,busy);
    if (u.model_close_button) gtk_widget_set_sensitive(u.model_close_button,!busy);
    if (u.model_open_button) gtk_widget_set_sensitive(u.model_open_button,!busy);
}
void reset_candidates(Ui& u) {
    gtk_text_buffer_set_text(u.alternative, "", -1);
    gtk_widget_set_visible(u.alternative_panel,FALSE);
    gtk_widget_set_sensitive(u.alternative_copy,FALSE);
    gtk_label_set_text(u.primary_label,"Translation");
    gtk_label_set_text(u.checks_label,"");
}
void invalidate_result(Ui& u){
    u.resolved_source.clear();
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
#ifdef UFT_HAVE_MODELS
            update_model_details(*u);
#endif
            gtk_label_set_text(u->model_status, d.result.cancelled ? "Cancelled." :
                !d.result.error.empty() ? d.result.error.c_str() : d.result.text.c_str());
            gtk_label_set_text(u->status, "Ready.");
        }
        else if (u->cancel_requested || d.result.cancelled) gtk_label_set_text(u->status, "Cancelled.");
        else if (!d.result.error.empty()) gtk_label_set_text(u->status, d.result.error.c_str());
        else {
            u->resolved_source=d.result.resolved_source;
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
    if(u.model_cancel_button)gtk_widget_set_sensitive(u.model_cancel_button,FALSE);
    if(u.model_operation&&u.model_status)gtk_label_set_text(u.model_status,"Cancelling after the current operation...");
    gtk_label_set_text(u.status, "Cancelling after the current model operation...");
}
gboolean close_request(GtkWindow*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    if(u.chooser_open)return TRUE;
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
        s.quant=u.quant;s.nmt_model=u.nmt_choice;
        uft::save_settings(u.root,s);
        gtk_label_set_text(u.status,"Preferences saved. LLM acceleration defaults to Automatic at startup.");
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
    if(u.nmt_choice==1)request.resources.nmt_model=uft::NmtModel::marian_en_id;
#ifdef UFT_HAVE_LLM
    if (request.mode == uft::Mode::llm || request.mode == uft::Mode::hybrid) {
        const auto index = u.quant;
        if (index >= uft::hymt::models.size()) {
            gtk_label_set_text(u.status, "Select a registered GGUF quantization.");
            return;
        }
        request.resources.llm_quant = uft::hymt::models[index].quant;
        request.resources.auto_gpu = !gtk_check_button_get_active(u.cpu_only);
        request.resources.gpu_layers = 0;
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
    u.resolved_source.clear();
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
    if(!u.model_choice)return uft::catalog::no_model;
    auto* row=gtk_list_box_get_selected_row(u.model_choice);
    if(!row)return uft::catalog::no_model;
    return u.visible_models.at(static_cast<std::size_t>(gtk_list_box_row_get_index(row)));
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
// Presence is only a quick local hint; verified status requires SHA-256.
std::string installation_hint(const Ui& u,std::size_t index){
    std::error_code ec;
    const auto entry=std::filesystem::symlink_status(uft::catalog::installed(u.root,index),ec);
    if(entry.type()==std::filesystem::file_type::not_found)return "Not installed — download or import below.";
    if(ec)return "Cannot inspect model path; use Verify installed.";
    const bool expected=uft::catalog::directory_model(index)?std::filesystem::is_directory(entry):std::filesystem::is_regular_file(entry);
    return expected?"Local entry present — use Verify installed to check integrity.":"Unexpected local entry — use Verify installed.";
}
void update_active_models(Ui& u){
    if(!u.active_models)return;
    const auto mode=gtk_drop_down_get_selected(u.mode);
    std::string label;
    if(mode!=1)label=std::string("NMT: ")+(u.nmt_choice==1?"OPUS-MT EN → ID":"NLLB-200 INT8");
    if(mode!=0){
        if(!label.empty())label+="  |  ";
        label+="LLM: HY-MT ";
        label+=uft::hymt::models[std::min<std::size_t>(u.quant,uft::hymt::models.size()-1)].quant;
    }
    gtk_label_set_text(u.active_models,label.c_str());
}
void update_model_details(Ui& u){
    if(!u.model_choice)return;
    const auto index=selected_model(u);
    const bool valid=uft::catalog::valid(index);
    gtk_widget_set_sensitive(u.model_details,valid);
    if(!valid){
        gtk_label_set_text(u.model_coverage,"No model selected. Select a model from the list.");
        gtk_label_set_text(u.selected_installation,"");
        gtk_label_set_text(u.selected_license,"");
        return;
    }
    const auto from=gtk_drop_down_get_selected(u.from),to=gtk_drop_down_get_selected(u.to);
    const bool supported=from<language_count&&to<language_count-1&&
        uft::catalog::supports_pair(index,language_codes[from],language_codes[to+1]);
    std::string info=index==0?
        "General multilingual NMT. Supports all eleven languages in this app. Recommended first test.":
        index==uft::catalog::marian_index?"Compact NMT model. English → Indonesian only.":
        "Translation-specialized LLM. Norwegian is not supported. Automatic CPU/Vulkan selection; CPU-only override available.";
    info+=supported?(from==0?" Possible source support; automatic detection must confirm.":" Current pair supported."):
        " Current pair unsupported (you can still install this model).";
    gtk_label_set_text(u.model_coverage,info.c_str());
    gtk_label_set_text(u.selected_installation,installation_hint(u,index).c_str());
    const char* links=index==0?
        "<a href=\"https://huggingface.co/facebook/nllb-200-distilled-600M\">NLLB terms (CC BY-NC 4.0)</a> · <a href=\"https://huggingface.co/osa911/nllb-200-distilled-600M-ct2-int8\">Model files</a>":
        index==uft::catalog::marian_index?
        "<a href=\"https://huggingface.co/manancode/opus-mt-en-id-ctranslate2-android\">OPUS-MT conversion terms / files</a> · <a href=\"https://huggingface.co/Helsinki-NLP/opus-mt-en-id\">Original terms</a>":
        "<a href=\"https://huggingface.co/tencent/HY-MT1.5-1.8B/blob/main/License.txt\">HY-MT license (excludes EU, UK, South Korea)</a> · <a href=\"https://huggingface.co/tencent/HY-MT1.5-1.8B-GGUF\">Model files</a>";
    gtk_label_set_markup(u.selected_license,links);
}
void model_selection_changed(Ui& u){
    if(u.rebuilding_catalog)return;
    gtk_check_button_set_active(u.model_license,FALSE);
    gtk_check_button_set_active(u.remove_confirm,FALSE);
    update_model_details(u);
    gtk_label_set_text(u.model_status,"Select the model, review its terms, then Download / resume. No search required.");
}
void refresh_catalog(Ui& u,bool choose_first=false){
    if(!u.model_choice||u.rebuilding_catalog)return;
    const auto old=selected_model(u);
    const auto from=gtk_drop_down_get_selected(u.from),to=gtk_drop_down_get_selected(u.to);
    const auto next=uft::catalog::matching(u.model_family,gtk_check_button_get_active(u.model_pair_only),
        from<language_count?language_codes[from]:"",
        to<language_count-1?language_codes[to+1]:"",
        gtk_editable_get_text(GTK_EDITABLE(u.catalog_query)));
    bool identical=next.count==u.visible_models.count;
    for(std::size_t i=0;identical&&i<next.count;++i)identical=next.at(i)==u.visible_models.at(i);
    if(!identical){
        u.rebuilding_catalog=true;
        // gtk_list_box_remove_all was introduced after GTK 4.10.
        while(auto* row=gtk_list_box_get_row_at_index(u.model_choice,0))gtk_list_box_remove(u.model_choice,GTK_WIDGET(row));
        u.visible_models=next;
        for(std::size_t i=0;i<next.count;++i){
            const auto index=next.at(i);
            auto* line=gtk_box_new(GTK_ORIENTATION_VERTICAL,3);
            gtk_widget_set_margin_start(line,12);gtk_widget_set_margin_end(line,12);
            gtk_widget_set_margin_top(line,10);gtk_widget_set_margin_bottom(line,10);
            auto* name=gtk_label_new(uft::catalog::labels[index]);
            gtk_label_set_xalign(GTK_LABEL(name),0);gtk_label_set_wrap(GTK_LABEL(name),TRUE);
            gtk_widget_add_css_class(name,"heading");
            gtk_box_append(GTK_BOX(line),name);
            const char* description=index==0?"Multilingual · recommended first test":
                index==uft::catalog::marian_index?"English → Indonesian · compact model":
                index==1?"Smaller GGUF · recommended first LLM test":index==2?"Larger GGUF · more memory":"Largest registered GGUF · more memory";
            auto* caption=gtk_label_new(description);
            gtk_label_set_xalign(GTK_LABEL(caption),0);gtk_widget_add_css_class(caption,"dim-label");
            gtk_box_append(GTK_BOX(line),caption);
            gtk_list_box_append(u.model_choice,line);
        }
        auto pos=next.position(old);
        if(pos==uft::catalog::no_model&&choose_first&&next.count)pos=0;
        gtk_list_box_select_row(u.model_choice,pos==uft::catalog::no_model?nullptr:gtk_list_box_get_row_at_index(u.model_choice,static_cast<int>(pos)));
        u.rebuilding_catalog=false;
        model_selection_changed(u);
    }else{
        if(choose_first&&selected_model(u)==uft::catalog::no_model&&next.count)
            gtk_list_box_select_row(u.model_choice,gtk_list_box_get_row_at_index(u.model_choice,0));
        update_model_details(u);
    }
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
    const auto mode=gtk_drop_down_get_selected(u.mode);
    if(uft::catalog::directory_model(index)){
#ifdef UFT_HAVE_NMT
        u.nmt_choice=index==0?0:1;
        if(mode!=2)gtk_drop_down_set_selected(u.mode,0);
#else
        gtk_label_set_text(u.model_status,"NMT backend is not compiled in this build.");return;
#endif
    }else{
#ifdef UFT_HAVE_LLM
        u.quant=static_cast<unsigned>(index-1);
        if(mode!=2)gtk_drop_down_set_selected(u.mode,1);
#else
        gtk_label_set_text(u.model_status,"LLM backend is not compiled in this build.");return;
#endif
    }
    invalidate_result(u);
    update_active_models(u);
    gtk_label_set_text(u.status,"Model selected for translation. Install it first if needed.");
    gtk_label_set_text(u.model_status,"Model selected. No download or inference started.");
    gtk_window_close(u.model_window);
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
    if(folder)gtk_file_dialog_select_folder(dialog,u.model_window,nullptr,complete,choice);
    else gtk_file_dialog_open(dialog,u.model_window,nullptr,complete,choice);
    g_object_unref(dialog);
}
#endif
void clear(GtkButton*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    gtk_text_buffer_set_text(u.source, "", -1);
    gtk_text_buffer_set_text(u.output, "", -1);
    gtk_text_buffer_set_text(u.glossary, "", -1);
    reset_candidates(u);
    gtk_label_set_text(u.status, "Ready. Open Models to install or select translation models.");
}
void swap(GtkButton*, gpointer data) {
    auto& u = *static_cast<Ui*>(data);
    if(u.busy||u.chooser_open)return;
    auto from = gtk_drop_down_get_selected(u.from);
    const auto to = gtk_drop_down_get_selected(u.to);
    if(from>=language_count||to>=language_count-1){
        gtk_label_set_text(u.status,"Select valid languages first.");return;
    }
    bool used_fallback=false;
    if(from==0){
        // A completed auto-detected result carries the resolved language from
        // the controller, not a guessed or parsed warning string.
        std::string resolved=u.resolved_source;
        if(resolved.empty()&&gtk_text_buffer_get_char_count(u.source)!=0){
            if(gtk_text_buffer_get_char_count(u.source)>128*1024){
                gtk_label_set_text(u.status,"Source is too large for automatic language detection. Choose an explicit language to swap.");return;
            }
            const auto input=read(u.source);
            if(input.size()>128*1024){
                gtk_label_set_text(u.status,"Source is too large for automatic language detection. Choose an explicit language to swap.");return;
            }
            try{resolved=uft::detect_language(input).language;}catch(...){}
            if(resolved.empty()){
                gtk_label_set_text(u.status,"Source language could not be detected reliably. Choose it explicitly, then swap.");return;
            }
        }
        if(!resolved.empty()){
            for(unsigned i=1;i<language_count;++i)if(resolved==language_codes[i]){from=i;break;}
            if(from==0){gtk_label_set_text(u.status,"Detected language is unsupported; choose an explicit source.");return;}
        }else{
            // No text and no detected language: return to the last explicit
            // selection, or the default opposite language for an empty pair.
            from=u.last_explicit_source;
            if(from==0||from>=language_count||from==to+1)from=to==0?2:1;
            used_fallback=true;
        }
    }
    if(from==to+1){
        gtk_label_set_text(u.status,"Source and target are the same. Choose a different language to swap.");return;
    }
    auto previous=read(u.output);
    gtk_drop_down_set_selected(u.from,to+1);
    gtk_drop_down_set_selected(u.to,from-1);
    gtk_text_buffer_set_text(u.glossary,"",-1);
    if(!previous.empty())gtk_text_buffer_set_text(u.source,previous.c_str(),-1);
    gtk_text_buffer_set_text(u.output,"",-1);
    u.resolved_source.clear();
    reset_candidates(u);
    // Marian is strictly one-way. Swap to the multilingual NMT adapter
    // instead of silently keeping a model that cannot translate the pair.
    bool changed_model=false;
    if(u.nmt_choice==1&&gtk_drop_down_get_selected(u.mode)!=1&&!(to+1==1&&from==2)){
        u.nmt_choice=0;changed_model=true;
#ifdef UFT_HAVE_MODELS
        update_active_models(u);
#else
        if(u.manual_nmt_choice)gtk_drop_down_set_selected(u.manual_nmt_choice,0);
#endif
    }
    std::string message=used_fallback?"Languages swapped; used the last explicit/default source for the empty input.":"Languages swapped.";
    if(previous.empty()&&!used_fallback)message+=" No translated text to move; original input kept.";
    if(changed_model)message+=" NMT changed to NLLB for the reversed pair; install it in Models if needed.";
    gtk_label_set_text(u.status,message.c_str());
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
#ifdef UFT_HAVE_MODELS
GtkLabel* detail_label(GtkWidget* parent,const char* text){
    auto* label=GTK_LABEL(gtk_label_new(text));
    gtk_label_set_xalign(label,0);gtk_label_set_wrap(label,TRUE);
    gtk_box_append(GTK_BOX(parent),GTK_WIDGET(label));
    return label;
}
gboolean close_model_window(GtkWindow*,gpointer data){
    auto& u=*static_cast<Ui*>(data);
    if(u.busy||u.chooser_open)return TRUE;
    gtk_check_button_set_active(u.model_license,FALSE);
    gtk_check_button_set_active(u.remove_confirm,FALSE);
    gtk_widget_set_visible(GTK_WIDGET(u.model_window),FALSE);
    gtk_window_present(u.window);
    return TRUE;
}
void open_models(GtkButton*,gpointer data){
    auto& u=*static_cast<Ui*>(data);
    if(u.busy||u.chooser_open)return;
    if(u.model_window){
        refresh_catalog(u,true);
        gtk_window_present(u.model_window);
        return;
    }
    // Lazily create one transient window. Keep the main UI and worker alive;
    // hiding it does not destroy widgets needed by in-flight operations.
    u.model_window=GTK_WINDOW(gtk_window_new());
    gtk_window_set_title(u.model_window,"Translation models");
    gtk_window_set_default_size(u.model_window,680,650);
    gtk_window_set_transient_for(u.model_window,u.window);
    gtk_window_set_destroy_with_parent(u.model_window,TRUE);
    gtk_window_set_modal(u.model_window,TRUE);
    g_signal_connect(u.model_window,"close-request",G_CALLBACK(close_model_window),&u);
    auto* outer=gtk_box_new(GTK_ORIENTATION_VERTICAL,12);
    gtk_widget_set_margin_top(outer,16);gtk_widget_set_margin_bottom(outer,16);
    gtk_widget_set_margin_start(outer,16);gtk_widget_set_margin_end(outer,16);
    gtk_window_set_child(u.model_window,outer);
    auto* scroll=gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll,TRUE);
    gtk_box_append(GTK_BOX(outer),scroll);
    auto* models=gtk_box_new(GTK_ORIENTATION_VERTICAL,12);
    u.model_controls=models;
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),models);
    auto* heading=detail_label(models,"Install or choose a translation model");
    gtk_widget_add_css_class(GTK_WIDGET(heading),"title-2");
    detail_label(models,"Models below are registered and verified by exact file hashes. Select a model, review its terms and download it directly. Search is optional.");
    auto* tabs=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);
    gtk_box_append(GTK_BOX(models),tabs);
    u.nmt_tab=GTK_TOGGLE_BUTTON(gtk_toggle_button_new_with_label("NMT · neural translation"));
    u.llm_tab=GTK_TOGGLE_BUTTON(gtk_toggle_button_new_with_label("LLM · translation language models"));
    gtk_toggle_button_set_group(u.llm_tab,u.nmt_tab);
    for(auto* tab:{u.nmt_tab,u.llm_tab}){
        gtk_widget_set_hexpand(GTK_WIDGET(tab),TRUE);
        gtk_box_append(GTK_BOX(tabs),GTK_WIDGET(tab));
    }
    u.model_family=gtk_drop_down_get_selected(u.mode)==1?uft::catalog::Family::llm:uft::catalog::Family::nmt;
    gtk_toggle_button_set_active(u.model_family==uft::catalog::Family::llm?u.llm_tab:u.nmt_tab,TRUE);
    u.model_choice=GTK_LIST_BOX(gtk_list_box_new());
    gtk_list_box_set_selection_mode(u.model_choice,GTK_SELECTION_SINGLE);
    gtk_list_box_set_activate_on_single_click(u.model_choice,TRUE);
    gtk_widget_add_css_class(GTK_WIDGET(u.model_choice),"boxed-list");
    gtk_list_box_set_placeholder(u.model_choice,gtk_label_new("No registered models match these filters."));
    gtk_box_append(GTK_BOX(models),GTK_WIDGET(u.model_choice));
    auto* details=gtk_box_new(GTK_ORIENTATION_VERTICAL,9);
    u.model_details=details;
    gtk_box_append(GTK_BOX(models),details);
    u.model_coverage=detail_label(details,"");
    u.selected_installation=detail_label(details,"");
    gtk_widget_add_css_class(GTK_WIDGET(u.selected_installation),"heading");
    u.selected_license=detail_label(details,"");
    u.model_license=GTK_CHECK_BUTTON(gtk_check_button_new_with_label("I accept the selected model's terms and am eligible to use it."));
    gtk_box_append(GTK_BOX(details),GTK_WIDGET(u.model_license));
    u.model_download_button=button(details,"Download / resume selected model",G_CALLBACK(+[](GtkButton*,gpointer p){
        model_action(*static_cast<Ui*>(p),ModelAction::download);
    }),&u);
    gtk_widget_add_css_class(u.model_download_button,"suggested-action");
    auto* manage=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(details),manage);
    button(manage,"Import local model",G_CALLBACK(choose_local),&u);
    button(manage,"Verify installed",G_CALLBACK(+[](GtkButton*,gpointer p){model_action(*static_cast<Ui*>(p),ModelAction::inspect);}),&u);
    auto* use=button(details,"Use selected model for translation",G_CALLBACK(use_selected_model),&u);
    gtk_widget_add_css_class(use,"suggested-action");
    auto* advanced=gtk_expander_new("Advanced: filters, Hugging Face search and removal");
    gtk_box_append(GTK_BOX(models),advanced);
    auto* extra=gtk_box_new(GTK_ORIENTATION_VERTICAL,8);
    gtk_expander_set_child(GTK_EXPANDER(advanced),extra);
    u.catalog_query=GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(u.catalog_query,"Filter this tab (offline)");
    gtk_entry_set_max_length(u.catalog_query,128);
    gtk_box_append(GTK_BOX(extra),GTK_WIDGET(u.catalog_query));
    u.model_pair_only=GTK_CHECK_BUTTON(gtk_check_button_new_with_label("Show only models for the current language pair"));
    gtk_box_append(GTK_BOX(extra),GTK_WIDGET(u.model_pair_only));
    detail_label(extra,"Online search only checks public repository matches; install from the registered list above.");
    auto* search_row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(extra),search_row);
    u.search=GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(u.search,"Search Hugging Face (optional)");
    gtk_entry_set_max_length(u.search,128);
    gtk_widget_set_hexpand(GTK_WIDGET(u.search),TRUE);
    gtk_box_append(GTK_BOX(search_row),GTK_WIDGET(u.search));
    button(search_row,"Search",G_CALLBACK(+[](GtkButton*,gpointer p){model_action(*static_cast<Ui*>(p),ModelAction::search);}),&u);
    auto* removal=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(extra),removal);
    u.remove_confirm=GTK_CHECK_BUTTON(gtk_check_button_new_with_label("Confirm removal of selected model"));
    gtk_box_append(GTK_BOX(removal),GTK_WIDGET(u.remove_confirm));
    auto* remove=button(removal,"Remove",G_CALLBACK(+[](GtkButton*,gpointer p){model_action(*static_cast<Ui*>(p),ModelAction::remove);}),&u);
    gtk_widget_add_css_class(remove,"destructive-action");
    // Status and cancel remain visible even when content is disabled.
    u.model_status=detail_label(outer,"No network request until Search or Download is clicked.");
    gtk_label_set_selectable(u.model_status,TRUE);
    auto* footer=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(outer),footer);
    u.model_cancel_button=button(footer,"Cancel operation",G_CALLBACK(cancel),&u);
    gtk_widget_set_sensitive(u.model_cancel_button,FALSE);
    u.model_close_button=button(footer,"Close",G_CALLBACK(+[](GtkButton*,gpointer p){
        auto& state=*static_cast<Ui*>(p);gtk_window_close(state.model_window);
    }),&u);
    g_signal_connect(u.model_choice,"row-selected",G_CALLBACK(+[](GtkListBox*,GtkListBoxRow*,gpointer p){
        model_selection_changed(*static_cast<Ui*>(p));
    }),&u);
    for(auto* tab:{u.nmt_tab,u.llm_tab})g_signal_connect(tab,"toggled",G_CALLBACK(+[](GtkToggleButton* tab,gpointer p){
        auto& state=*static_cast<Ui*>(p);
        if(!gtk_toggle_button_get_active(tab))return;
        state.model_family=tab==state.nmt_tab?uft::catalog::Family::nmt:uft::catalog::Family::llm;
        // Filters are tab-local; do not leave a hidden query from the other family.
        state.rebuilding_catalog=true;
        gtk_editable_set_text(GTK_EDITABLE(state.catalog_query),"");
        state.rebuilding_catalog=false;
        refresh_catalog(state,true);
    }),&u);
    g_signal_connect(u.catalog_query,"changed",G_CALLBACK(+[](GtkEditable*,gpointer p){refresh_catalog(*static_cast<Ui*>(p));}),&u);
    g_signal_connect(u.model_pair_only,"toggled",G_CALLBACK(+[](GtkCheckButton*,gpointer p){refresh_catalog(*static_cast<Ui*>(p));}),&u);
    refresh_catalog(u,true);
    const auto active=u.model_family==uft::catalog::Family::nmt?
        (u.nmt_choice==1?uft::catalog::marian_index:std::size_t{0}):static_cast<std::size_t>(u.quant+1);
    const auto pos=u.visible_models.position(active);
    if(pos!=uft::catalog::no_model)gtk_list_box_select_row(u.model_choice,gtk_list_box_get_row_at_index(u.model_choice,static_cast<int>(pos)));
    gtk_window_present(u.model_window);
}
#endif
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
    u->swap_button=button(controls, "Swap", G_CALLBACK(swap), u);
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
#ifdef UFT_HAVE_LLM
    u->cpu_only=GTK_CHECK_BUTTON(gtk_check_button_new_with_label("LLM CPU only"));
    gtk_widget_set_tooltip_text(GTK_WIDGET(u->cpu_only),"Unchecked = Automatic: choose conservative Radeon 680M Vulkan offload based on available memory, or CPU. Recoverable Vulkan failures retry on CPU.");
    gtk_box_append(GTK_BOX(resource_row),GTK_WIDGET(u->cpu_only));
    gtk_widget_set_sensitive(GTK_WIDGET(u->cpu_only),FALSE);
    g_signal_connect(u->mode,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){
        auto& state=*static_cast<Ui*>(p);
        gtk_widget_set_sensitive(GTK_WIDGET(state.cpu_only),gtk_drop_down_get_selected(state.mode)!=0);
    }),u);
#endif
#ifdef UFT_HAVE_MODELS
    auto* model_row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(controls_group),model_row);
    u->model_open_button=button(model_row,"Models — download / select",G_CALLBACK(open_models),u);
    gtk_widget_add_css_class(u->model_open_button,"suggested-action");
    u->active_models=detail_label(model_row,"");
    gtk_widget_set_hexpand(GTK_WIDGET(u->active_models),TRUE);
    g_signal_connect(u->mode,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){update_active_models(*static_cast<Ui*>(p));}),u);
#endif
#ifndef UFT_HAVE_MODELS
    // Custom builds without the model manager still support manually installed
    // registered models and the existing non-content preferences.
#ifdef UFT_HAVE_NMT
    auto* manual_nmt=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(controls_group),manual_nmt);
    gtk_box_append(GTK_BOX(manual_nmt),gtk_label_new("NMT model"));
    const char* manual_nmt_labels[]={"NLLB-200 INT8","OPUS-MT EN → ID",nullptr};
    u->manual_nmt_choice=GTK_DROP_DOWN(gtk_drop_down_new_from_strings(manual_nmt_labels));
    gtk_box_append(GTK_BOX(manual_nmt),GTK_WIDGET(u->manual_nmt_choice));
#endif
#ifdef UFT_HAVE_LLM
    auto* manual_llm=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_box_append(GTK_BOX(controls_group),manual_llm);
    gtk_box_append(GTK_BOX(manual_llm),gtk_label_new("HY-MT quantization"));
    const char* manual_quant_labels[]={"Q4_K_M","Q6_K","Q8_0",nullptr};
    u->manual_quant=GTK_DROP_DOWN(gtk_drop_down_new_from_strings(manual_quant_labels));
    gtk_box_append(GTK_BOX(manual_llm),GTK_WIDGET(u->manual_quant));
#endif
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
        u->nmt_choice=s.nmt_model;
#ifdef UFT_HAVE_LLM
        u->quant=s.quant;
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
    for(auto* selector:{u->from,u->to,u->mode})
        g_signal_connect(selector,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){invalidate_result(*static_cast<Ui*>(p));}),u);
#ifndef UFT_HAVE_MODELS
    if(u->manual_nmt_choice){
        gtk_drop_down_set_selected(u->manual_nmt_choice,u->nmt_choice);
        g_signal_connect(u->manual_nmt_choice,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){
            auto& state=*static_cast<Ui*>(p);
            const auto index=gtk_drop_down_get_selected(state.manual_nmt_choice);
            if(index<2){state.nmt_choice=index;invalidate_result(state);}
        }),u);
    }
    if(u->manual_quant){
        gtk_drop_down_set_selected(u->manual_quant,u->quant);
        g_signal_connect(u->manual_quant,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){
            auto& state=*static_cast<Ui*>(p);
            const auto index=gtk_drop_down_get_selected(state.manual_quant);
            if(index<3){state.quant=index;invalidate_result(state);}
        }),u);
    }
#endif
    const auto initial_source=gtk_drop_down_get_selected(u->from);
    if(initial_source>0&&initial_source<language_count)u->last_explicit_source=initial_source;
    g_signal_connect(u->from,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){
        auto& state=*static_cast<Ui*>(p);
        const auto source=gtk_drop_down_get_selected(state.from);
        if(source>0&&source<language_count)state.last_explicit_source=source;
    }),u);
#ifdef UFT_HAVE_MODELS
    update_active_models(*u);
    for(auto* selector:{u->from,u->to})g_signal_connect(selector,"notify::selected",G_CALLBACK(+[](GObject*,GParamSpec*,gpointer p){
        auto& state=*static_cast<Ui*>(p);
        if(state.model_window&&gtk_widget_get_visible(GTK_WIDGET(state.model_window)))refresh_catalog(state);
    }),u);
#endif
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
        g_signal_emit_by_name(u->swap_button,"clicked");
        require(read(u->source)=="Selamat pagi."&&read(u->output).empty()&&
                gtk_drop_down_get_selected(u->from)==2&&gtk_drop_down_get_selected(u->to)==0&&
                read(u->glossary).empty(),"Swap lost the translated text or retained stale state.");
        gtk_drop_down_set_selected(u->from,0);gtk_drop_down_set_selected(u->to,1);
        gtk_text_buffer_set_text(u->output,"Selamat pagi.",-1);
        u->resolved_source="en";
        g_signal_emit_by_name(u->swap_button,"clicked");
        require(gtk_drop_down_get_selected(u->from)==2&&gtk_drop_down_get_selected(u->to)==0&&read(u->source)=="Selamat pagi."&&read(u->output).empty(),"Auto-source swap lost the resolved direction.");
        gtk_drop_down_set_selected(u->from,0);gtk_drop_down_set_selected(u->to,1);
        gtk_text_buffer_set_text(u->source,"",-1);
        g_signal_emit_by_name(u->swap_button,"clicked");
        require(gtk_drop_down_get_selected(u->from)==2&&gtk_drop_down_get_selected(u->to)==0,"Empty auto-source swap failed.");
        gtk_drop_down_set_selected(u->from,0);gtk_drop_down_set_selected(u->to,1);
        gtk_text_buffer_set_text(u->source,"Hi",-1);
        g_signal_emit_by_name(u->swap_button,"clicked");
        require(gtk_drop_down_get_selected(u->from)==0&&read(u->source)=="Hi","Ambiguous auto-source swap guessed a language.");
        gtk_drop_down_set_selected(u->from,1);gtk_drop_down_set_selected(u->to,1);
        gtk_drop_down_set_selected(u->mode,0);u->nmt_choice=1;
        g_signal_emit_by_name(u->swap_button,"clicked");
        require(u->nmt_choice==0&&gtk_drop_down_get_selected(u->from)==2&&gtk_drop_down_get_selected(u->to)==0,"Reversed Marian retained an unsupported adapter.");
        gtk_text_buffer_set_text(u->output,"Old output",-1);
        gtk_text_buffer_set_text(u->source,"New input",-1);
        require(read(u->output).empty(),"Input edit left stale output.");
        gtk_drop_down_set_selected(u->from,1);gtk_drop_down_set_selected(u->to,1);
        gtk_drop_down_set_selected(u->mode,0);
        gtk_text_buffer_set_text(u->output,"Old candidate",-1);
        gtk_drop_down_set_selected(u->mode,1);
        require(read(u->output).empty(),"Engine change left stale output.");
#ifdef UFT_HAVE_MODELS
        require(!u->model_window,"Model window was created at startup.");
        gtk_drop_down_set_selected(u->mode,0);
        g_signal_emit_by_name(u->model_open_button,"clicked");
        require(u->model_window&&gtk_widget_get_visible(GTK_WIDGET(u->model_window))&&
            gtk_window_get_modal(u->model_window)&&gtk_window_get_transient_for(u->model_window)==u->window,
            "Dedicated modal model window failed.");
        require(u->model_family==uft::catalog::Family::nmt&&u->visible_models.count==2&&selected_model(*u)==0,
            "NMT list did not expose default download.");
        require(std::string_view(gtk_label_get_text(u->selected_installation)).starts_with("Not installed"),"Missing model hint incorrect.");
        g_signal_emit_by_name(u->model_download_button,"clicked");
        require(!u->busy&&std::string_view(gtk_label_get_text(u->model_status)).starts_with("Read the selected model license"),"Download without acceptance started a worker.");
        gtk_check_button_set_active(u->model_license,TRUE);
        gtk_toggle_button_set_active(u->llm_tab,TRUE);
        require(u->visible_models.count==3&&selected_model(*u)==1&&!gtk_check_button_get_active(u->model_license),"LLM tab leaked selection or consent.");
        gtk_list_box_select_row(u->model_choice,gtk_list_box_get_row_at_index(u->model_choice,2));
        gtk_drop_down_set_selected(u->mode,2);
        use_selected_model(nullptr,u);
        require(u->quant==2&&gtk_drop_down_get_selected(u->mode)==2&&!gtk_widget_get_visible(GTK_WIDGET(u->model_window)),
            "LLM selection did not preserve hybrid mode or close the window.");
        g_signal_emit_by_name(u->model_open_button,"clicked");
        gtk_toggle_button_set_active(u->nmt_tab,TRUE);
        gtk_check_button_set_active(u->model_license,TRUE);
        gtk_editable_set_text(GTK_EDITABLE(u->catalog_query),"OPUS");
        require(selected_model(*u)==uft::catalog::no_model&&!gtk_check_button_get_active(u->model_license),
                "Filtered catalog retained hidden selection or consent.");
        gtk_list_box_select_row(u->model_choice,gtk_list_box_get_row_at_index(u->model_choice,0));
        require(selected_model(*u)==uft::catalog::marian_index,"Filtered catalog index incorrect.");
#ifdef UFT_HAVE_NMT
        use_selected_model(nullptr,u);
        require(u->nmt_choice==1&&gtk_drop_down_get_selected(u->mode)==2,
                "NMT selection did not preserve hybrid mode.");
#endif
        // A transfer has an independent visible cancel button; closing is
        // refused while busy so completion cannot target destroyed widgets.
        g_signal_emit_by_name(u->model_open_button,"clicked");
        busy_state(*u,true);
        require(gtk_widget_get_sensitive(u->model_cancel_button)&&!gtk_widget_get_sensitive(u->model_close_button),
                "Model-window cancellation controls inconsistent.");
        gtk_window_close(u->model_window);
        require(gtk_widget_get_visible(GTK_WIDGET(u->model_window)),"Busy model window closed.");
        busy_state(*u,false);
        gtk_window_close(u->model_window);
        require(!gtk_widget_get_visible(GTK_WIDGET(u->model_window)),"Ready model window did not close.");
        std::puts("wayland_model_window_and_swap=passed");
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
        gtk_drop_down_set_selected(u->mode,0);u->nmt_choice=0;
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
