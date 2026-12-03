#include "nmt.hpp"
#include "model_catalog.hpp"
#include "segmentation.hpp"
#include <ctranslate2/translator.h>
#include <ctranslate2/logging.h>
#include <sentencepiece_processor.h>
#include <glib.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

namespace uft {
namespace {
namespace fs = std::filesystem;
using catalog::Asset;
constexpr const auto& assets = catalog::nllb_assets;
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
void verify(const fs::path& dir, std::stop_token stop) {
    if (!fs::is_directory(fs::symlink_status(dir)))
        throw std::runtime_error("Install the approved NLLB model first (see Model setup in README).");
    for (const auto& item : fs::directory_iterator(dir)) {
        if (std::none_of(assets.begin(), assets.end(), [&](const Asset& a) { return item.path().filename() == a.name; }))
            throw std::runtime_error("Unexpected model file; use the exact approved package.");
    }
    // Reused buffer and streaming digest keep verification memory bounded.
    std::array<char, 128 * 1024> buffer{};
    for (const auto& asset : assets) {
        check_stop(stop);
        const auto path = dir / asset.name;
        if (!fs::is_regular_file(fs::symlink_status(path)) || fs::file_size(path) != asset.size)
            throw std::runtime_error(std::string("Missing or invalid model asset: ") + asset.name);
        std::ifstream input(path, std::ios::binary);
        if (!input) throw std::runtime_error("Cannot read model asset.");
        std::unique_ptr<GChecksum, decltype(&g_checksum_free)> hash(g_checksum_new(G_CHECKSUM_SHA256), g_checksum_free);
        if (!hash) throw std::runtime_error("Cannot initialize model verification.");
        while (input.read(buffer.data(), buffer.size()) || input.gcount() > 0) {
            check_stop(stop);
            g_checksum_update(hash.get(), reinterpret_cast<const guchar*>(buffer.data()), input.gcount());
        }
        if (input.bad() || !input.eof() || std::string_view(g_checksum_get_string(hash.get())) != asset.sha)
            throw std::runtime_error(std::string("Model integrity check failed: ") + asset.name);
    }
}
}
struct NllbEngine::Impl {
    sentencepiece::SentencePieceProcessor tokenizer;
    std::unique_ptr<ctranslate2::Translator> translator;
    unsigned threads = 0;
};
NllbEngine::NllbEngine(fs::path dir) : path_(std::move(dir)) {}
NllbEngine::~NllbEngine() = default;
Capabilities NllbEngine::capabilities() const {
    Capabilities caps;
    for (auto [a,b] : pairs) { (void)b; caps.languages.emplace_back(a); }
    return caps;
}
void NllbEngine::unload() noexcept { impl_.reset(); }
void NllbEngine::load(const fs::path& dir, const Resources& resources, std::stop_token stop, const Progress& progress) {
    if (dir != path_) throw std::runtime_error("Only the registered NLLB package is supported.");
    const unsigned threads = std::clamp(resources.cpu_threads, 1u, 16u);
    if (impl_ && impl_->threads == threads) return;
    unload(); // Never hold two model copies while changing thread settings.
    check_stop(stop);
    verify(dir, stop);
    auto next = std::make_unique<Impl>();
    if (!next->tokenizer.Load((dir / "sentencepiece.bpe.model").string()).ok())
        throw std::runtime_error("Cannot load NLLB tokenizer.");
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
    const auto src = code(request.source), dst = code(request.target);
    if (src.empty() || dst.empty()) return fail("Select explicit supported source and target languages; detection is pending.");
    if (!request.context.empty()) return fail("This model adapter does not support external context.");
    if (request.text.size() > 128 * 1024) return fail("Input is too large for this preview; translate smaller sections.");
    if (!g_utf8_validate(request.text.data(), static_cast<gssize>(request.text.size()), nullptr)) return fail("Source text must be valid UTF-8 without embedded NULs.");
    struct Retention { NllbEngine& self; bool retain; ~Retention(){if(!retain) self.unload();} } retention{*this, request.resources.retain_model};
    try {
        load(path_, request.resources, stop, {});
        std::string output;
        output.reserve(request.text.size());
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
        std::vector<std::vector<std::string>> prefix{{dst}};
        bool segmented=false;
        auto encode=[&](std::string_view body){
            check_stop(stop);
            std::vector<std::string> pieces;
            if(!impl_->tokenizer.Encode(std::string(body),&pieces).ok()||pieces.empty())
                throw std::runtime_error("Source tokenization failed.");
            return pieces;
        };
        auto render=[&](std::string_view body,std::vector<std::string> pieces){
            check_stop(stop);
            if(const auto found=memo.find(body);found!=memo.end()){output.append(found->second);return;}
            if(pieces.empty()||pieces.size()>510)throw std::runtime_error("Invalid segment token budget.");
            // Current NLLB tokenizer layout: source language prefix, pieces, EOS.
            pieces.insert(pieces.begin(), src);
            pieces.emplace_back("</s>");
            auto batch = impl_->translator->translate_batch({std::move(pieces)}, prefix, opts);
            check_stop(stop);
            if (batch.size() != 1 || batch[0].hypotheses.empty())
                throw std::runtime_error("Translation engine returned no candidate.");
            auto tokens = std::move(batch[0].hypotheses[0]);
            if (tokens.size() < 3 || tokens.front() != dst || tokens.back() != "</s>")
                throw std::runtime_error("Incomplete or invalid translation; no partial result was returned.");
            tokens.pop_back();
            tokens.erase(tokens.begin());
            if (std::any_of(tokens.begin(), tokens.end(), [](const auto& token) {
                return token == "<unk>" || token == "<s>" || token == "<pad>" || token == "</s>" || token == "<mask>" ||
                       std::any_of(pairs.begin(), pairs.end(), [&](const auto& p){ return token == p.second; });
            })) throw std::runtime_error("Unexpected control or unknown token in translation.");
            for (const auto& token : tokens) {
                const auto id = impl_->tokenizer.PieceToId(token);
                if (id == impl_->tokenizer.unk_id() || impl_->tokenizer.IdToPiece(id) != token)
                    throw std::runtime_error("Translation contains a token outside the SentencePiece vocabulary.");
            }
            std::string decoded;
            if (!impl_->tokenizer.Decode(tokens, &decoded).ok() || decoded.empty())
                throw std::runtime_error("Target detokenization failed.");
            output.append(decoded);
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
            if (start == std::string_view::npos) output.append(line);
            else {
                const auto tail = line.find_last_not_of(" \t");
                auto body = line.substr(start, tail-start+1);
                output.append(line.substr(0,start));
                if(const auto found=memo.find(body);found!=memo.end())output.append(found->second);
                else {
                    auto pieces=encode(body);
                    if(pieces.size()<=510)render(body,std::move(pieces));
                    else {
                        segmented=true;
                        // Do not truncate or break a single over-budget sentence.
                        const auto chunks=segmentation::plan(body,510,[&](std::string_view part){return encode(part).size();});
                        for(std::size_t i=0;i<chunks.size();++i){
                            const auto& part=chunks[i];
                            render(part.text,encode(part.text));
                            output.append(part.separator);
                            if(part.separator.empty()&&i+1<chunks.size()&&request.target!="ja"&&request.target!="zh-Hans")
                                output.push_back(' ');
                            if(output.size()>2*1024*1024)throw std::runtime_error("Translation exceeds the bounded output size.");
                            if(progress)progress(static_cast<double>(pos+start+(part.text.data()-body.data())+part.text.size())/request.text.size());
                        }
                    }
                }
                output.append(line.substr(tail+1));
            }
            pos = last;
            if (pos < request.text.size()) {
                output.push_back(request.text[pos++]);
                if (output.back() == '\r' && pos < request.text.size() && request.text[pos] == '\n')
                    output.push_back(request.text[pos++]);
            }
            if(output.size()>2*1024*1024)return fail("Translation exceeds the bounded output size; use smaller sections.");
            if (progress) progress(static_cast<double>(pos) / request.text.size());
        }
        Result r;
        r.text = std::move(output);
        if(segmented)r.warnings.emplace_back("Long lines were split at conservative sentence boundaries; cross-segment context may be lost. Review the result.");
        return r;
    } catch (const Cancelled&) { return cancelled(); }
      catch (const std::exception& e) {
        // Runtime errors are returned to the UI only; no persistent diagnostics.
        return stop.stop_requested() ? cancelled() : fail(e.what());
    }
}
}
