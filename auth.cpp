#include "auth.h"
#include "structures.h"

#include <crypt.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>

namespace fs = std::filesystem;
using namespace std;

namespace {

struct AuthHeader {
    char magic[4];
    uint32_t version;
    char hash[128];
};
static_assert(sizeof(AuthHeader) == 136, "AuthHeader must be 136 bytes");

const char AUTH_MAGIC[4] = {'A', 'U', 'T', 'H'};
constexpr uint32_t AUTH_VERSION = 3;

void remove_file(const string& path) {
    error_code ec;
    fs::remove(path, ec);
}

bool replace_file(const string& tmp, const string& target, string& error) {
    error_code ec;
    fs::rename(tmp, target, ec);
    if (ec) {
        error = "Не удалось сохранить файл учётных данных.";
        return false;
    }
    return true;
}

string make_salt() {
    random_device rd;
    uint64_t high = static_cast<uint64_t>(rd());
    uint64_t low = static_cast<uint64_t>(rd());
    static const char* chars = "abcdefghijklmnopqrstuvwxyz0123456789";
    const int chars_len = 36;
    string salt;
    for (int i = 0; i < 16; ++i) {
        salt += chars[(high >> (i * 4)) % chars_len];
    }
    return salt;
}

bool write_auth_file(const string& hash_str, string& error) {
    const string tmp = string(AUTH_FILE) + ".tmp";
    remove_file(tmp);

    ofstream out(tmp, ios::binary | ios::trunc);
    if (!out) {
        error = "Не удалось создать файл учётных данных.";
        return false;
    }

    AuthHeader header{};
    memcpy(header.magic, AUTH_MAGIC, sizeof(header.magic));
    header.version = AUTH_VERSION;
    strncpy(header.hash, hash_str.c_str(), sizeof(header.hash) - 1);

    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    if (!out) { error = "Ошибка записи файла учётных данных."; remove_file(tmp); return false; }

    out.flush();
    if (!out) { error = "Ошибка записи файла учётных данных."; remove_file(tmp); return false; }
    out.close();
    if (!out) { error = "Ошибка записи файла учётных данных."; remove_file(tmp); return false; }

    if (!replace_file(tmp, AUTH_FILE, error)) { remove_file(tmp); return false; }
    return true;
}

} // namespace

string Hash(const string& password) {
    string salt = make_salt();
    string setting = "$5$" + salt;
    char* result = crypt(password.c_str(), setting.c_str());
    return result ? string(result) : string();
}

bool check_or_set_password(const string& password, bool& first_run, string& error) {
    first_run = false;
    error.clear();

    if (password.empty()) {
        error = "Пароль не может быть пустым.";
        return false;
    }

    error_code ec;
    bool exists = fs::exists(AUTH_FILE, ec);
    if (ec) { error = "Не удалось проверить файл учётных данных."; return false; }

    if (!exists) {
        string hash_str = Hash(password);
        if (hash_str.empty()) { error = "Не удалось вычислить хеш пароля."; return false; }
        if (!write_auth_file(hash_str, error)) return false;
        first_run = true;
        return true;
    }

    uintmax_t size = fs::file_size(AUTH_FILE, ec);
    if (ec) { error = "Не удалось получить размер файла учётных данных."; return false; }

    if (size != sizeof(AuthHeader)) {
        error = "Файл учётных данных повреждён.";
        return false;
    }

    ifstream in(AUTH_FILE, ios::binary);
    if (!in) { error = "Не удалось открыть файл учётных данных."; return false; }

    AuthHeader header{};
    if (!in.read(reinterpret_cast<char*>(&header), sizeof(header))) {
        error = "Файл учётных данных повреждён.";
        return false;
    }

    if (memcmp(header.magic, AUTH_MAGIC, sizeof(AUTH_MAGIC)) != 0 ||
        header.version != AUTH_VERSION) {
        error = "Файл учётных данных повреждён.";
        return false;
    }

    string saved_hash(header.hash);
    char* result = crypt(password.c_str(), saved_hash.c_str());
    string computed_hash = result ? string(result) : string();
    if (computed_hash.empty() || saved_hash != computed_hash) {
        error = "Неверный пароль!";
        return false;
    }

    return true;
}
