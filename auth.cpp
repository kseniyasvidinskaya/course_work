#include "auth.h"
#include "structures.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;
using namespace std;

namespace {

struct AuthHeader {
    char magic[4];
    uint32_t version;
    uint64_t salt;
    uint64_t hash;
};
static_assert(sizeof(AuthHeader) == 24, "AuthHeader must be 24 bytes");

const char AUTH_MAGIC[4] = {'A', 'U', 'T', 'H'};
constexpr uint32_t AUTH_VERSION = 2;

void remove_file(const string& path) {
    error_code ec;
    fs::remove(path, ec);
}

bool replace_file(const string& tmp, const string& target, string& error) {
#ifdef _WIN32
    if (!MoveFileExA(tmp.c_str(), target.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "Не удалось сохранить файл учётных данных.";
        return false;
    }
    return true;
#else
    error_code ec;
    fs::rename(tmp, target, ec);
    if (ec) {
        error = "Не удалось сохранить файл учётных данных.";
        return false;
    }
    return true;
#endif
}

bool write_auth_file(uint64_t salt, uint64_t hash, string& error) {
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
    header.salt = salt;
    header.hash = hash;

    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    if (!out) {
        error = "Ошибка записи файла учётных данных.";
        remove_file(tmp);
        return false;
    }

    out.flush();
    if (!out) {
        error = "Ошибка записи файла учётных данных.";
        remove_file(tmp);
        return false;
    }
    out.close();
    if (!out) {
        error = "Ошибка записи файла учётных данных.";
        remove_file(tmp);
        return false;
    }

    if (!replace_file(tmp, AUTH_FILE, error)) {
        remove_file(tmp);
        return false;
    }
    return true;
}

uint64_t make_salt(string& error) {
    try {
        random_device rd;
        uint64_t high = static_cast<uint64_t>(rd());
        uint64_t low = static_cast<uint64_t>(rd());
        return (high << 32) ^ low;
    } catch (...) {
        error = "Не удалось получить случайное значение соли.";
        return 0;
    }
}


uint64_t legacy_hash(const string& password) {
    uint64_t hash = 1469598103934665603ULL;
    for (unsigned char c : password) {
        hash ^= static_cast<uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

}

uint64_t Hash(const string& password) {
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : password) {
        hash ^= static_cast<uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

uint64_t HashWithSalt(uint64_t salt, const string& password) {
    uint64_t hash = 14695981039346656037ULL;
    for (int i = 0; i < 8; ++i) {
        hash ^= (salt >> (i * 8)) & 0xFFULL;
        hash *= 1099511628211ULL;
    }
    for (unsigned char c : password) {
        hash ^= static_cast<uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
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
    if (ec) {
        error = "Не удалось проверить файл учётных данных.";
        return false;
    }

    if (!exists) {
        string salt_error;
        uint64_t salt = make_salt(salt_error);
        if (!salt_error.empty()) {
            error = salt_error;
            return false;
        }
        if (!write_auth_file(salt, HashWithSalt(salt, password), error)) return false;
        first_run = true;
        return true;
    }

    uintmax_t size = fs::file_size(AUTH_FILE, ec);
    if (ec) {
        error = "Не удалось получить размер файла учётных данных.";
        return false;
    }

    if (size == sizeof(uint64_t)) {
        ifstream in(AUTH_FILE, ios::binary);
        if (!in) {
            error = "Не удалось открыть файл учётных данных.";
            return false;
        }
        uint64_t old_hash = 0;
        if (!in.read(reinterpret_cast<char*>(&old_hash), sizeof(old_hash))) {
            error = "Файл учётных данных повреждён";
            return false;
        }
        in.close();
        if (Hash(password) != old_hash && legacy_hash(password) != old_hash) {
            error = "Неверный пароль!";
            return false;
        }
        string salt_error;
        uint64_t salt = make_salt(salt_error);
        if (!salt_error.empty()) {
            error = salt_error;
            return false;
        }
        return write_auth_file(salt, HashWithSalt(salt, password), error);
    }

    if (size != sizeof(AuthHeader)) {
        error = "Файл учётных данных повреждён.";
        return false;
    }

    ifstream in(AUTH_FILE, ios::binary);
    if (!in) {
        error = "Не удалось открыть файл учётных данных.";
        return false;
    }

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

    if (HashWithSalt(header.salt, password) != header.hash) {
        error = "Неверный пароль!";
        return false;
    }

    return true;
}
