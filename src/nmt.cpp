#include "nmt.hpp"
#include "model_catalog.hpp"
#include "segmentation.hpp"
#include "asset_reader.hpp"
#include <ctranslate2/translator.h>
#include <ctranslate2/logging.h>
#include <sentencepiece_processor.h>
#include <glib.h>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

namespace uft {
namespace {
namespace fs = std::filesystem;
using catalog::Asset;
constexpr std::array pairs{
    std::pair{"en","eng_Latn"}, std::pair{"id","ind_Latn"},
    std::pair{"ja","jpn_Jpan"}, std::pair{"de","deu_Latn"},
    std::pair{"nb","nob_Latn"}, std::pair{"nn","nno_Latn"},
    std::pair{"zh-Hans","zho_Hans"}, std::pair{"ko","kor_Hang"},
    std::pair{"ar","arb_Arab"}, std::pair{"fr","fra_Latn"},
    std::pair{"es","spa_Latn"}
};
std::string code(std::string_view lang) {
    for (auto [a,b] : pairs) if (lang == a) return b;
    return {};
}
struct Cancelled {};
void check_stop(std::stop_token stop) { if (stop.stop_requested()) throw Cancelled{}; }
Result fail(std::string message) { Result r; r.error = std::move(message); return r; }
Result cancelled() { Result r; r.cancelled = true; return r; }
void verify(const fs::path& dir, std::span<const Asset> assets, std::stop_token stop) {
    if (!fs::is_directory(fs::symlink_status(dir)))
        throw std::runtime_error("Install the selected approved NMT model first (see Model setup in README).");
    for (const auto& item : fs::directory_iterator(dir)) {
        if (std::none_of(assets.begin(), assets.end(), [&](const Asset& a) { return item.path().filename() == a.name; }))
            throw std::runtime_error("Unexpected model file; use the exact approved package.");
    }
    for (const auto& asset : assets) {
        check_stop(stop);
        const auto path = dir / asset.name;
        std::unique_ptr<GChecksum, decltype(&g_checksum_free)> hash(g_checksum_new(G_CHECKSUM_SHA256), g_checksum_free);
        if (!hash) throw std::runtime_error("Cannot initialize model verification.");
        asset_reader::read_exact(path,asset.size,[&]{check_stop(stop);},[&](std::string_view bytes){
            g_checksum_update(hash.get(),reinterpret_cast<const guchar*>(bytes.data()),static_cast<gssize>(bytes.size()));
        });
        if (std::string_view(g_checksum_get_string(hash.get())) != asset.sha)
            throw std::runtime_error(std::string("Model integrity check failed: ") + asset.name);
    }
}
}
struct NllbEngine::Impl {
    sentencepiece::SentencePieceProcessor tokenizer;
    std::unique_ptr<sentencepiece::SentencePieceProcessor> target_tokenizer;
    NmtModel model=NmtModel::nllb;
    std::unique_ptr<ctranslate2::Translator> translator;
    unsigned threads = 0;
};
NllbEngine::NllbEngine(fs::path dir,fs::path marian_dir) : path_(std::move(dir)),marian_path_(std::move(marian_dir)) {}
NllbEngine::~NllbEngine() = default;
Capabilities NllbEngine::capabilities() const {
    Capabilities caps;
    for (auto [a,b] : pairs) { (void)b; caps.languages.emplace_back(a); }
    return caps;
}
void NllbEngine::unload() noexcept { impl_.reset(); }
void NllbEngine::load(const fs::path& dir, const Resources& resources, std::stop_token stop, const Progress& progress) {
    const bool marian=resources.nmt_model==NmtModel::marian_en_id;
    if((!marian&&resources.nmt_model!=NmtModel::nllb)||dir.empty()||dir!=(marian?marian_path_:path_))
        throw std::runtime_error("Only registered NMT packages are supported.");
    const unsigned threads = std::clamp(resources.cpu_threads, 1u, 16u);
    if (impl_ && impl_->threads == threads && impl_->model==resources.nmt_model) return;
    unload(); // Never hold two model copies while changing thread settings.
    check_stop(stop);
    verify(dir,catalog::directory_assets(marian?catalog::marian_index:0),stop);
    auto next = std::make_unique<Impl>();
    next->model=resources.nmt_model;
    if (!next->tokenizer.Load((dir / (marian?"source.spm":"sentencepiece.bpe.model")).string()).ok())
        throw std::runtime_error("Cannot load NMT source tokenizer.");
    if(marian){
        next->target_tokenizer=std::make_unique<sentencepiece::SentencePieceProcessor>();
        if(!next->target_tokenizer->Load((dir/"target.spm").string()).ok())
            throw std::runtime_error("Cannot load Marian target tokenizer.");
    }
    check_stop(stop);
    ctranslate2::set_log_level(ctranslate2::LogLevel::Off);
    ctranslate2::models::ModelLoader loader(dir.string());
    loader.device = ctranslate2::Device::CPU;
    loader.compute_type = ctranslate2::ComputeType::INT8;
    ctranslate2::ReplicaPoolConfig config;
    config.num_threads_per_replica = threads;
    config.max_queued_batches = 1;
    next->translator = std::make_unique<ctranslate2::Translator>(loader, config);
    next->threads = threads;
    check_stop(stop);
    impl_ = std::move(next);
    if (progress) progress(0.0);
}
Result NllbEngine::translate(const Request& request, std::stop_token stop, const Progress& progress) {
    const bool marian=request.resources.nmt_model==NmtModel::marian_en_id;
    if(marian&&(request.source!="en"||request.target!="id"))return fail("OPUS-MT currently supports English to Indonesian only.");
    const auto src = code(request.source), dst = code(request.target);
    if (src.empty() || dst.empty()) return fail("Select explicit supported source and target languages; detection is pending.");
    if (!request.context.empty()) return fail("This model adapter does not support external context.");
    if (request.text.size() > 128 * 1024) return fail("Input is too large for this preview; translate smaller sections.");
    if (!g_utf8_validate(request.text.data(), static_cast<gssize>(request.text.size()), nullptr)) return fail("Source text must be valid UTF-8 without embedded NULs.");
    struct Retention { NllbEngine& self; bool retain; ~Retention(){if(!retain) self.unload();} } retention{*this, request.resources.retain_model};
    try {
        check_stop(stop);
        load(marian?marian_path_:path_, request.resources, stop, {});
        auto& target_tokenizer=marian?*impl_->target_tokenizer:impl_->tokenizer;
        std::string output;
        output.reserve(request.text.size());
        constexpr std::size_t output_limit=2*1024*1024;
        auto append=[&](std::string_view bytes){
            if(bytes.size()>output_limit-output.size())throw std::runtime_error("Translation exceeds the bounded output size.");
            output.append(bytes);
        };
        // Identical independent line bodies have the same language pair, model and decoding settings.
        // Store only this request's results, never a cross-request cache or history.
        std::unordered_map<std::string_view,std::string> memo;
        std::size_t memo_bytes=0;
        std::size_t pos = 0;
        ctranslate2::TranslationOptions opts;
        opts.beam_size = 4; // Quality-first; no greedy-only cancellation callback.
        opts.sampling_topk = 1; // No random sampling; request-local identical-line reuse.
        opts.max_input_length = 0; // Never silently truncate.
        opts.max_decoding_length = 768;
        opts.return_end_token = true;
        opts.end_token = std::string("</s>");
        std::vector<std::vector<std::string>> prefix;
        if(!marian)prefix={{dst}};
        bool segmented=false;
        auto encode=[&](std::string_view body){
            check_stop(stop);
            std::vector<std::string> pieces;
            if(!impl_->tokenizer.Encode(std::string(body),&pieces).ok()||pieces.empty())
                throw std::runtime_error("Source tokenization failed.");
            return pieces;
        };
        // Budget probes only need the number of tokens. Use integer IDs
        // rather than allocating a vector of token strings at each candidate
        // boundary; actual decode input still uses the original pieces.
        auto count_tokens=[&](std::string_view body){
            check_stop(stop);
            std::vector<int> ids;
            if(!impl_->tokenizer.Encode(std::string(body),&ids).ok()||ids.empty())
                throw std::runtime_error("Source tokenization failed.");
            return ids.size();
        };
        auto render=[&](std::string_view body,std::vector<std::string> pieces){
            check_stop(stop);
            if(const auto found=memo.find(body);found!=memo.end()){append(found->second);return;}
            if(pieces.empty()||pieces.size()>510)throw std::runtime_error("Invalid segment token budget.");
            // NLLB uses a source language prefix; the pinned Marian package uses pieces + EOS.
            if(!marian)pieces.insert(pieces.begin(), src);
            pieces.emplace_back("</s>");
            // initializer_list elements are const and copy the token vector.
            // Build one owned batch explicitly and move the prepared tokens.
            std::vector<std::vector<std::string>> input_batch;
            input_batch.emplace_back(std::move(pieces));
            auto batch = impl_->translator->translate_batch(input_batch, prefix, opts);
            check_stop(stop);
            if (batch.size() != 1 || batch[0].hypotheses.empty())
                throw std::runtime_error("Translation engine returned no candidate.");
            auto tokens = std::move(batch[0].hypotheses[0]);
            if (tokens.size() < (marian?2U:3U) || (!marian&&tokens.front()!=dst) || tokens.back() != "</s>")
                throw std::runtime_error("Incomplete or invalid translation; no partial result was returned.");
            tokens.pop_back();
            if(!marian)tokens.erase(tokens.begin());
            if (std::any_of(tokens.begin(), tokens.end(), [](const auto& token) {
                return token == "<unk>" || token == "<s>" || token == "<pad>" || token == "</s>" || token == "<mask>" ||
                       std::any_of(pairs.begin(), pairs.end(), [&](const auto& p){ return token == p.second; });
            })) throw std::runtime_error("Unexpected control or unknown token in translation.");
            for (const auto& token : tokens) {
                const auto id = target_tokenizer.PieceToId(token);
                if (id == target_tokenizer.unk_id() || target_tokenizer.IdToPiece(id) != token)
                    throw std::runtime_error("Translation contains a token outside the SentencePiece vocabulary.");
            }
            std::string decoded;
            if (!target_tokenizer.Decode(tokens, &decoded).ok() || decoded.empty() || !quality::valid_utf8(decoded))
                throw std::runtime_error("Target detokenization failed.");
            append(decoded);
            if(memo.size()<64 && decoded.size()<=256*1024-memo_bytes) {
                memo_bytes+=decoded.size();
                memo.emplace(body,std::move(decoded));
            }
        };
        while (pos < request.text.size()) {
            check_stop(stop);
            const auto end = request.text.find_first_of("\r\n", pos);
            const auto last = end == std::string::npos ? request.text.size() : end;
            auto line = std::string_view(request.text).substr(pos, last-pos);
            const auto start = line.find_first_not_of(" \t");
            if (start == std::string_view::npos) append(line);
            else {
                const auto tail = line.find_last_not_of(" \t");
                auto body = line.substr(start, tail-start+1);
                append(line.substr(0,start));
                if(const auto found=memo.find(body);found!=memo.end())append(found->second);
                else {
                    auto pieces=encode(body);
                    if(pieces.size()<=510)render(body,std::move(pieces));
                    else {
                        segmented=true;
                        // Do not truncate or break a single over-budget sentence.
                        const auto chunks=segmentation::plan(body,510,count_tokens);
                        for(std::size_t i=0;i<chunks.size();++i){
                            const auto& part=chunks[i];
                            if(const auto found=memo.find(part.text);found!=memo.end())append(found->second);
                            else render(part.text,encode(part.text));
                            append(part.separator);
                            if(part.separator.empty()&&i+1<chunks.size()&&request.target!="ja"&&request.target!="zh-Hans")
                                append(" ");
                            if(progress)progress(static_cast<double>(pos+start+(part.text.data()-body.data())+part.text.size())/request.text.size());
                            check_stop(stop);
                        }
                    }
                }
                append(line.substr(tail+1));
            }
            pos = last;
            if (pos < request.text.size()) {
                append(std::string_view(request.text).substr(pos++,1));
                if (output.back() == '\r' && pos < request.text.size() && request.text[pos] == '\n')
                    append(std::string_view(request.text).substr(pos++,1));
            }
            if (progress) progress(static_cast<double>(pos) / request.text.size());
            check_stop(stop);
        }
        check_stop(stop);
        Result r;
        r.text = std::move(output);
        if(marian)r.warnings.emplace_back("Experimental OPUS-MT English-to-Indonesian model; broader quality and upstream tokenizer parity are not yet verified.");
        if(segmented)r.warnings.emplace_back("Long lines were split at conservative sentence boundaries; cross-segment context may be lost. Review the result.");
        return r;
    } catch (const Cancelled&) { return cancelled(); }
      catch (const std::exception& e) {
        // Runtime errors are returned to the UI only; no persistent diagnostics.
        return stop.stop_requested() ? cancelled() : fail(e.what());
    }
}
}
