#pragma once
#include "asset_reader.hpp"
#include <string>
#include <vector>

namespace uft::evaluation_input {
inline constexpr std::size_t file_limit=8*1024*1024;
inline constexpr std::size_t row_limit=128*1024;
inline constexpr std::size_t row_count_limit=10000;
// Read a regular, stable local file. Refuse final symlinks and FIFOs;
// exact length and metadata checks are provided by the descriptor reader.
// Preserve empty LF-delimited rows, strip one CR before LF/EOF, and
// do not synthesize an extra row after a terminal newline.
inline std::vector<std::string> lines(const std::filesystem::path& path){
    if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(path)))
        throw std::runtime_error("Evaluation input must be a regular file, not a symlink.");
    const auto length=std::filesystem::file_size(path);
    if(!length||length>file_limit)throw std::runtime_error("Invalid evaluation file size (limit 8 MiB).");
    std::vector<std::string> rows;
    std::string line;
    auto finish=[&]{
        if(rows.size()>=row_count_limit)throw std::runtime_error("Too many evaluation rows.");
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        rows.emplace_back(std::move(line));
        line.clear();
    };
    asset_reader::read_exact(path,length,[]{},[&](std::string_view chunk){
        while(!chunk.empty()){
            const auto nl=chunk.find('\n');
            const auto part=chunk.substr(0,nl);
            if(part.size()>row_limit-line.size())throw std::runtime_error("Evaluation line exceeds 128 KiB.");
            line.append(part);
            if(nl==std::string_view::npos)break;
            finish();
            chunk.remove_prefix(nl+1);
        }
    });
    if(!line.empty())finish();
    if(rows.empty())throw std::runtime_error("Invalid evaluation row count.");
    return rows;
}
}
