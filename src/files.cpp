#include "files.h"

#include <fstream>

bool readFile(const fs::path &file, std::string &out, size_t limit) {
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) return false;
    auto size = fs::file_size(file, ec);
    if (ec || size > limit) return false;
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::string bytes(size, '\0');
    if (size && !in.read(bytes.data(), std::streamsize(size))) return false;
    if (in.peek() != std::char_traits<char>::eof() || in.bad()) return false;
    out = std::move(bytes);
    return true;
}

bool writeFile(const fs::path &file, const std::string &content) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    fs::path tmp = file;
    tmp += ".chablis-tmp";
    auto tempStatus = fs::symlink_status(tmp, ec);
    if (tempStatus.type() != fs::file_type::not_found && (ec || !fs::is_regular_file(tempStatus))) return false;
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(content.data(), std::streamsize(content.size()));
        out.flush();
        if (!out) {
            out.close();
            fs::remove(tmp, ec);
            return false;
        }
    }
    auto perms = fs::status(file, ec).permissions();
    if (!ec && perms != fs::perms::unknown) fs::permissions(tmp, perms, ec);
    fs::rename(tmp, file, ec);
    if (!ec) return true;
    fs::remove(tmp, ec);
    return false;
}

bool removeRegularFile(const fs::path &file) {
    std::error_code ec;
    auto status = fs::symlink_status(file, ec);
    if (status.type() == fs::file_type::not_found) return true;
    if (ec || !fs::is_regular_file(status)) return false;
    fs::remove(file, ec);
    return !ec;
}

bool backupOnce(const fs::path &file, const fs::path &folder) {
    std::error_code ec;
    if (!fs::exists(file, ec)) return true;
    fs::path to = folder / file.filename();
    if (fs::exists(to, ec)) return true;
    std::string content;
    return readFile(file, content) && writeFile(to, content);
}
