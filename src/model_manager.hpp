#pragma once
#include "core.hpp"
#include <cstddef>
#include <utility>

namespace uft {
class ModelManager {
public:
    explicit ModelManager(std::filesystem::path root) : root_(std::move(root)) {}
    Result search(std::string query, std::stop_token) const;
    Result inspect(std::size_t index, std::stop_token) const;
    Result download(std::size_t index, bool license_accepted, std::stop_token, const Progress&) const;
    Result import_gguf(std::size_t index, const std::filesystem::path& source, bool license_accepted, std::stop_token, const Progress&) const;
    Result import_directory(std::size_t index, const std::filesystem::path& source, bool license_accepted, std::stop_token, const Progress&) const;
    Result remove(std::size_t index, std::stop_token) const;
private:
    std::filesystem::path root_;
};
}
